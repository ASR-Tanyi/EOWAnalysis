#!/usr/bin/env python3
"""Rebuild and compare native-ABI game functions from the indexed main NSO."""

import argparse
from contextlib import closing
import hashlib
import json
from pathlib import Path
import sqlite3
import subprocess
import tempfile

from elftools.elf.elffile import ELFFile

from eow import verified_image
from images import ROOT
from indexer import address_name, select_function
from match import (FLAGS, TARGET, compile_object, measure, object_function, object_functions,
                   place_branches, target_lookup, write_disassembly)
from match_startup import NO_POST_SCHEDULING, placement_script, write_json

SOURCES = ROOT / "matching/game"
CPU = "cortex_a57"
DEFAULT_ZIG = ROOT / "build/zig-0.12.1/ziglang/zig"
COMMON_FLAGS = ("-ffreestanding", "-nostdlibinc", "-mno-implicit-float", "-mno-outline-atomics")
NO_MACHINE_SCHEDULING = ("-mllvm", "-enable-misched=false")
NO_UNWIND = ("-fno-unwind-tables", "-fno-asynchronous-unwind-tables")
SCHEDULING_VARIANTS = ((), NO_POST_SCHEDULING, ("-fPIC",), ("-fPIC", *NO_POST_SCHEDULING),
                       NO_MACHINE_SCHEDULING, (*NO_MACHINE_SCHEDULING, *NO_POST_SCHEDULING))
VARIANTS = (*SCHEDULING_VARIANTS, *(NO_UNWIND + flags for flags in SCHEDULING_VARIANTS))
OPTS = ("O2", "Os", "O3", "O1", "Oz")


def link_body(ld, obj, work, entry, symbol, relocs, records, resolve, data_bindings):
    script, elf = work / "placement.ld", work / "candidate.elf"
    placement_script(script, entry, (symbol,), discard_unwind=True)
    with obj.open("rb") as stream:
        table = ELFFile(stream).get_section_by_name(".symtab")
        symbols = {s.name: True for s in table.iter_symbols() if s["st_shndx"] == "SHN_UNDEF"}
    symbols.update((r.symbol, r.undefined) for r in relocs)
    symbols.pop(symbol, None)
    bindings = {}
    for name, undefined in symbols.items():
        address = data_bindings.get(name)
        if address is None:
            address = resolve(name, undefined)
        if address is not None:
            bindings[name] = address
    definitions = [f"--defsym={name}={address:#x}" for name, address in bindings.items()]
    subprocess.run([*ld, "-T", str(script), "-e", symbol, *definitions, "-o", str(elf), str(obj)], check=True)
    for record in records:
        record.pop("reason", None)
        record["status"] = "linked"
        if record["symbol"] in bindings:
            record["destination"] = address_name(bindings[record["symbol"]] + (record["addend"] or 0))
    body, _ = object_function(elf, symbol, linked_at=entry)
    return body


def rebuild(db, exefs, zig, output, selectors):
    image = verified_image(db, exefs, "main")
    layout = json.loads((SOURCES / "layout.json").read_text())
    if image.build_id != layout["build_id"]:
        raise ValueError("Game matching addresses require the documented main build")
    wanted = {select_function(db, s)[1].start for s in selectors}
    available = {image.base + int(rva, 16) for rvas in layout["sources"].values() for rva in rvas}
    if wanted - available:
        raise ValueError("A selected function has no game reconstruction")
    bindings = {name: image.base + int(rva, 16) for name, rva in layout["bindings"].items()}

    cc = [str(zig.resolve()), "cc"]
    ld = [str(zig.resolve()), "ld.lld", "-m", "aarch64elf", "--gc-sections"]
    compiler = dict(clang=subprocess.check_output([*cc, "--version"], text=True).splitlines()[0],
                    linker=subprocess.check_output([*ld, "--version"], text=True).strip(),
                    target=TARGET, cpu=CPU, flags=[*FLAGS, *COMMON_FLAGS])
    output.mkdir(parents=True, exist_ok=True)
    reports = []
    with tempfile.TemporaryDirectory(dir=output) as tmp:
        work = Path(tmp)
        obj = work / "candidate.o"
        for source, rvas in layout["sources"].items():
            functions = []
            for rva in rvas:
                _, fn = select_function(db, f"main:{rva}")
                if not wanted or fn.start in wanted:
                    functions.append(fn)
            if not functions:
                continue
            path = SOURCES / source
            originals = {fn.start: image.nso.view(fn.start - image.base, fn.end - fn.start) for fn in functions}
            candidates = {fn.start: [] for fn in functions}
            best = {}
            profiles = ((opt, flags) for flags in VARIANTS for opt in OPTS)
            for opt, flags in profiles:
                pending = [fn for fn in functions if not candidates[fn.start] or not candidates[fn.start][-1]["exact"]]
                if not pending:
                    break
                profile = " ".join((opt, *flags))
                compile_object(cc, CPU, opt, path, obj, extra_flags=(*COMMON_FLAGS, *flags))
                with object_functions(obj) as read:
                    for fn in pending:
                        symbol = f"f_{fn.start:x}"
                        resolve = target_lookup(db, "main", fn.start, symbol)
                        raw, relocs = read(symbol)
                        placed, records = place_branches(raw, relocs, fn.start, resolve)
                        if any(r["status"] == "pending" for r in records):
                            placed = link_body(ld, obj, work, fn.start, symbol, relocs, records, resolve, bindings)
                        metric = measure(originals[fn.start], raw, placed, records)
                        candidates[fn.start].append(dict(profile=profile, **metric))
                        rank = (not metric["exact"], metric["placed_different_bytes"],
                                -metric["equal_words_at_same_offset"])
                        if fn.start not in best or rank < best[fn.start][0]:
                            best[fn.start] = rank, profile, placed, records
            for fn in functions:
                rva = fn.start - image.base
                original = originals[fn.start]
                _, profile, placed, records = best[fn.start]
                folder = output / f"{rva:x}"
                folder.mkdir(exist_ok=True)
                (folder / "original.bin").write_bytes(original)
                (folder / "rebuilt.bin").write_bytes(placed)
                write_disassembly(folder, original, placed, records, fn.start)
                write_json(folder / "relocations.json", records)
                report = dict(function=address_name(fn.start), symbol=f"f_{fn.start:x}",
                              source=str(path.relative_to(ROOT)), original_bytes=len(original),
                              original_sha256=hashlib.sha256(original).hexdigest(),
                              build_id=image.build_id, compiler=compiler,
                              selected=profile, candidates=candidates[fn.start])
                write_json(folder / "report.json", report)
                reports.append(report)
                diff = next(r["placed_different_bytes"] for r in report["candidates"] if r["profile"] == profile)
                print(f"{report['function']:16} {len(original):4} -> {len(placed):4} bytes, "
                      f"{diff:3} differing, {profile}", flush=True)
    write_json(output / "report.json", dict(compiler=compiler, functions=reports))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("selectors", nargs="*", help="main:alias or main:0xRVA (default: all game rebuilds)")
    parser.add_argument("--zig", type=Path, default=DEFAULT_ZIG, help="Zig executable (default: build/zig-0.12.1/ziglang/zig)")
    parser.add_argument("--out", type=Path, default=ROOT / "build/game-matching")
    parser.add_argument("--exefs", type=Path, default=ROOT / "ExeFS")
    parser.add_argument("--db", type=Path, default=ROOT / "build/index.sqlite")
    args = parser.parse_args()
    with closing(sqlite3.connect(args.db.resolve().as_uri() + "?mode=ro", uri=True)) as db:
        rebuild(db, args.exefs, args.zig, args.out, args.selectors)


if __name__ == "__main__":
    main()
