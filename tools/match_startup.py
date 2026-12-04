#!/usr/bin/env python3
"""Compare native C reconstructions along the rtld entry's call graph."""

import argparse
from collections import defaultdict, deque
from contextlib import closing
from functools import cache
from importlib import metadata
import json
from pathlib import Path
import sqlite3
import subprocess
import sys
import tempfile

from eow import verified_image
from images import BASE, ROOT
from indexer import address_name, display_names, select_function
from match import FLAGS, TARGET, compile_object, measure, object_function, write_disassembly

SOURCES = ROOT / "matching"
LAYOUT = SOURCES / "startup" / "layout.json"
ENTRY_ADAPTER = "startup/rtld/rtld_entry.S"
CC = [sys.executable, "-m", "ziglang", "cc"]
LD = [sys.executable, "-m", "ziglang", "ld.lld", "-m", "aarch64elf", "--gc-sections"]
PROFILES = ("O1", "O2", "O3", "Os", "Oz")
EXTRA_FLAGS = ("-ffreestanding", "-fPIC", "-fsemantic-interposition",
               "-fno-unwind-tables", "-fno-asynchronous-unwind-tables")
NO_POST_SCHEDULING = ("-mllvm", "-enable-post-misched=false")
ENTRY_SECTIONS = ("rtld_nso_entry", "rtld_entry", "rtld_dispatch_exception")


def write_json(path, value):
    path.write_text(json.dumps(value, indent=2) + "\n", encoding="utf-8")


def placement_script(path, entry, symbols, *, discard_unwind=False):
    sections = "\n".join(f"    KEEP(*(.text.{symbol}))" for symbol in symbols)
    discard = "  /DISCARD/ : { *(.eh_frame .eh_frame_hdr) }\n" if discard_unwind else ""
    path.write_text(f"""SECTIONS {{
  .text {entry:#x} : SUBALIGN(4) {{
{sections}
    *(.text .text.*)
  }}
  .rodata : {{ *(.rodata .rodata.*) }}
  .got : {{ *(.got .got.*) }}
  .data : {{ *(.data .data.*) }}
  .bss : {{ *(.bss .bss.*) }}
{discard}}}
""", encoding="utf-8")


def read_extent(elf, addr, symbols):
    chunks = []
    # Each read checks the symbol address, including adjacency for the entry
    # header, compiler output, and exception adapter.
    for symbol in symbols:
        code, _ = object_function(elf, symbol, linked_at=addr)
        chunks.append(code)
        addr += len(code)
    return chunks


def module_callbacks(db, image_for):
    """Recover the callbacks for the five modules supplied at boot."""
    root = BASE["rtld"]
    init, fini = root + 0x1670, root + 0x16e0
    extra = defaultdict(list)
    resolved = {root + 0x16a0, root + 0x1714}
    for phase, tag, size_tag, site_offset, caller, site, label in (
        ("INIT", 12, 27, 0x144, init, root + 0x16a0, "constructor"),
        ("FINI", 13, 28, 0x48, fini, root + 0x1714, "destructor"),
    ):
        modules = reversed(BASE) if phase == "INIT" else iter(BASE)
        for module in modules:
            # The initialization walk skips the loader's own, first list entry.
            if module == "rtld" and phase == "INIT":
                continue
            image = image_for(module)
            dynamic = image.nso.dyn
            entry = image.base + dynamic[tag]
            extra[caller].append((site, "module callback", entry, f"{module} DT_{phase}"))
            array_site = entry + site_offset
            if not db.execute("SELECT 1 FROM edges WHERE src=? AND site=? AND kind='call-register'",
                              (entry, array_site)).fetchone():
                raise ValueError(f"Missing DT_{phase}_ARRAY call in {module}")
            begin = image.base + dynamic[tag + 13]
            end = begin + dynamic[size_tag]
            slots = list(db.execute("""SELECT p.slot,p.target,p.encoding FROM pointers p
                                       JOIN functions f ON f.addr=p.target
                                       WHERE p.slot>=? AND p.slot<? ORDER BY p.slot""", (begin, end)))
            if [slot for slot, _, _ in slots] == list(range(begin, end, 8)):
                resolved.add(array_site)
            if phase == "FINI":
                slots.reverse()
            for slot, target, encoding in slots:
                extra[entry].append((array_site, f"{label} array", target,
                                     f"DT_{phase}_ARRAY slot {address_name(slot)} ({encoding})"))
    return extra, resolved


def walk_startup(db, fixtures, references, image_for):
    """Visit the startup callees by call-site order, following import bridges."""
    reconstructed = {fn.start: filename for _, fn, _, filename in fixtures}
    names = display_names(db)
    extra, resolved_sites = module_callbacks(db, image_for)
    for selector, site_rva, target_selector, kind, reason in references:
        module, fn = select_function(db, selector)
        site = BASE[module] + int(site_rva, 16)
        if not fn.start <= site < fn.end:
            raise ValueError(f"{selector}: address reference has a site outside the function")
        _, target = select_function(db, target_selector)
        extra[fn.start].append((site, kind, target.start, reason))
        resolved_sites.add(site)

    root = BASE["rtld"]
    frontier = deque([(root, None)])
    visited, rows, open_transfers = {root}, [], []
    while frontier:
        addr, via = frontier.popleft()
        evidence, = db.execute("SELECT evidence FROM functions WHERE addr=?", (addr,)).fetchone()
        bridge = evidence == "PLT" or addr == root + 0x19a4
        status = "C reconstruction" if addr in reconstructed else "assembly bridge" if bridge else "pending"
        rows.append(dict(function=address_name(addr), name=names[addr], status=status, via=via))
        if addr not in reconstructed and not bridge:
            continue

        transfers = db.execute("""SELECT site,kind,target,detail FROM edges
                                  WHERE src=? AND kind!='fallthrough' ORDER BY site,kind,target""", (addr,))
        edges = [row for row in transfers if row[2] is not None or row[0] not in resolved_sites]
        for site, kind, target, reason in sorted([*edges, *extra[addr]], key=lambda r: r[0]):
            link = dict(caller=address_name(addr), site=address_name(site), kind=kind)
            if reason:
                link["detail"] = reason
            if target is None:
                open_transfers.append(link)
            elif target in names and target not in visited:
                frontier.append((target, link))
                visited.add(target)
    order = {row["function"]: i for i, row in enumerate(rows)}
    missing = set(map(address_name, reconstructed)) - order.keys()
    if missing:
        raise ValueError(f"Startup reconstructions outside the walk: {', '.join(sorted(missing))}")
    return order, rows, open_transfers


def rebuild(db, exefs, output, selectors=(), opts=PROFILES):
    layout = json.loads(LAYOUT.read_text(encoding="utf-8"))

    @cache
    def image_for(module):
        image = verified_image(db, exefs, module)
        if image.build_id != layout["modules"][module]["build_id"]:
            raise ValueError(f"{module}: startup placements require the documented NSO build")
        return image

    fixtures = []
    addresses = {name: {} for name in layout["modules"]}
    for selector, symbol, filename in layout["functions"]:
        module, fn = select_function(db, selector)
        fixtures.append((module, fn, symbol, filename))
        addresses[module][symbol] = fn.start
    order, visits, open_transfers = walk_startup(db, fixtures, layout["address_references"], image_for)
    fixtures.sort(key=lambda row: order[address_name(row[1].start)])
    for module, data in layout["modules"].items():
        addresses[module].update({symbol: BASE[module] + int(rva, 16) for symbol, rva in data["bindings"].items()})
    if selectors:
        wanted = {select_function(db, selector)[1].start for selector in selectors}
        fixtures = [row for row in fixtures if row[1].start in wanted]
        if {row[1].start for row in fixtures} != wanted:
            raise ValueError("A selected function has no startup reconstruction")

    output.mkdir(parents=True, exist_ok=True)
    version = dict(ziglang=metadata.version("ziglang"),
                   clang=subprocess.check_output([*CC, "--version"], text=True).splitlines()[0],
                   target=TARGET, cpu="cortex_a57", flags=[*FLAGS, *EXTRA_FLAGS])
    reports = []
    with tempfile.TemporaryDirectory(dir=output) as temp:
        work = Path(temp)

        @cache
        def compile_source(filename, opt, extra):
            source = SOURCES / filename
            obj = work / Path(filename).with_suffix(f".{opt}-{len(extra)}.o")
            obj.parent.mkdir(parents=True, exist_ok=True)
            compile_object(CC, version["cpu"], opt, source, obj, extra_flags=(*EXTRA_FLAGS, *extra))
            return obj

        shim = work / "rtld_entry_asm.o"
        for module, fn, symbol, filename in fixtures:
            image = image_for(module)
            original = bytes(image.nso.image[fn.start - image.base:fn.end - image.base])
            folder = output / module / f"{fn.start - image.base:x}"
            folder.mkdir(parents=True, exist_ok=True)
            compound = (module, fn.start) == ("rtld", BASE["rtld"])
            symbols = ENTRY_SECTIONS if compound else (symbol,)
            script = work / "placement.ld"
            placement_script(script, fn.start, symbols)
            if compound:
                subprocess.run([*CC, "-target", TARGET, "-c", str(SOURCES / ENTRY_ADAPTER), "-o", str(shim)], check=True)
            bindings = [f"--defsym={name}={addr:#x}" for name, addr in addresses[module].items() if name != symbol]

            attempts = []
            best = None
            variants = [(), NO_POST_SCHEDULING]
            if module == "rtld":
                variants.append(("-mgeneral-regs-only",))
            if compound:
                variants.append(("-mgeneral-regs-only", "-fomit-frame-pointer", "-falign-loops=4"))
            profiles = [(opt, extra, link_flags) for extra in variants for opt in dict.fromkeys(opts)
                        for link_flags in ((), ("--no-relax",))]
            for opt, extra, link_flags in profiles:
                profile = " ".join((opt, *extra, *link_flags))
                obj = compile_source(filename, opt, extra)
                elf = work / f"candidate-{opt}.elf"
                inputs = [shim, obj] if compound else [obj]
                subprocess.run([*LD, *link_flags, "-T", str(script), "-e", symbols[0], *bindings,
                                "-o", str(elf), *map(str, inputs)], check=True)
                chunks = read_extent(elf, fn.start, symbols)
                actual = b"".join(chunks)
                metrics = measure(original, actual, actual, [])
                if compound:
                    header, body, exception = chunks
                    c_original = original[0x14:0x90]
                    metrics["c_body"] = {
                        "original_bytes": len(c_original), "compiled_bytes": len(body),
                        "differing_bytes": measure(c_original, body, body, [])["placed_different_bytes"],
                        "assembly_bytes": len(header) + len(exception),
                    }
                attempts.append(dict(profile=profile, **metrics))
                rank = (metrics["placed_different_bytes"], abs(len(actual) - len(original)))
                if best is None or rank < best[0]:
                    best = (rank, profile, actual, elf.read_bytes())
            _, profile, actual, elf = best
            (folder / "rebuilt.elf").write_bytes(elf)
            (folder / "original.bin").write_bytes(original)
            (folder / "rebuilt.bin").write_bytes(actual)
            write_disassembly(folder, original, actual, [], fn.start)
            report = dict(function=address_name(fn.start), build_id=image.build_id, symbol=symbol,
                          source=filename, original_bytes=len(original), compiler=version,
                          selected=profile, candidates=attempts)
            if compound:
                report["entry_adapter"] = ENTRY_ADAPTER
            write_json(folder / "report.json", report)
            reports.append(report)
            print(f"{report['function']:16} {symbol:38} {profile}: {best[0][0]} differing bytes", flush=True)
    write_json(output / "report.json", dict(compiler=version, functions=reports,
                                             visits=visits, open_transfers=open_transfers))
    return reports


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("selectors", nargs="*", help="module:alias or module:0xRVA (default: the full startup pass)")
    parser.add_argument("--opts", nargs="+", choices=PROFILES, default=PROFILES)
    parser.add_argument("--db", type=Path, default=ROOT / "build/index.sqlite")
    parser.add_argument("--exefs", type=Path, default=ROOT / "ExeFS")
    parser.add_argument("--out", type=Path, default=ROOT / "build/startup-matching")
    args = parser.parse_args()
    with closing(sqlite3.connect(args.db.resolve().as_uri() + "?mode=ro", uri=True)) as db:
        rebuild(db, args.exefs, args.out, args.selectors, args.opts)


if __name__ == "__main__":
    main()
