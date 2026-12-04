#!/usr/bin/env python3
"""Compare Clang code generation on fixed native-ABI samples from main."""

import argparse
from contextlib import closing
from dataclasses import dataclass
import hashlib
import json
from pathlib import Path
import shlex
import sqlite3
import subprocess
import tempfile

from eow import verified_image
from images import ROOT
from indexer import select_function
from match import FLAGS, TARGET, compile_object, measure, object_function, object_functions, place_branches, target_lookup
from match_startup import EXTRA_FLAGS, LAYOUT, LD, PROFILES, placement_script

BUILD_ID = "9f221e1afa65ba5443e955158ab97da871e5e41f"
CPU = "cortex-a57"
GAME_FLAGS = ("-ffreestanding", "-nostdlibinc")
STARTUP_FLAGS = (*EXTRA_FLAGS, "-nostdlibinc")
GAME_SAMPLES = {
    "game/setters.c": (0xbde10, 0xbde3c, 0xbde5c, 0xbde7c, 0xbde9c),
    "game/tree.c": (0x2362258,),
    "game/compiler_probes.c": (0x275d5bc, 0x2749f50, 0x16b86d4, 0x16b8838),
}
VARIANTS = {"default": (), "no-implicit-float": ("-mno-implicit-float",)}


@dataclass(frozen=True)
class Sample:
    rva: int
    symbol: str
    original: bytes


def collect_samples(db, image, layout):
    def sample(rva, symbol):
        _, fn = select_function(db, f"main:{rva:#x}")
        return Sample(rva, symbol, bytes(image.nso.image[rva:fn.end - image.base]))

    game = {
        path: [sample(rva, f"f_{image.base + rva:x}") for rva in rvas]
        for path, rvas in GAME_SAMPLES.items()
    }
    startup = {}
    for selector, symbol, path in layout["functions"]:
        module, rva = selector.split(":")
        if module == "main":
            startup.setdefault(path, []).append(sample(int(rva, 16), symbol))
    return {"game": game, "startup": startup}


def score(s, raw, placed, records):
    result = measure(s.original, raw, placed, records)
    if result["pending_relocations"]:
        raise ValueError(f"Unresolved relocations in {s.symbol}: {records}")
    return dict(rva=hex(s.rva), symbol=s.symbol, original_bytes=len(s.original),
                matching_bytes=max(len(s.original), len(placed)) - result["placed_different_bytes"], **result)


def compare(db, image, compilers, output):
    layout = json.loads(LAYOUT.read_text(encoding="utf-8"))
    if image.build_id != BUILD_ID or layout["modules"]["main"]["build_id"] != BUILD_ID:
        raise ValueError("The sample addresses and linker bindings require the documented main build")
    corpora = collect_samples(db, image, layout)
    bindings = {name: image.base + int(rva, 16) for name, rva in layout["modules"]["main"]["bindings"].items()}
    for samples in corpora["startup"].values():
        bindings.update((s.symbol, image.base + s.rva) for s in samples)
    source_root = ROOT / "matching"
    source_hashes = {
        name: hashlib.sha256((source_root / name).read_bytes()).hexdigest()
        for corpus in corpora.values() for name in corpus
    }
    report = dict(build_id=BUILD_ID, input_sha256=image.sha256, target=TARGET, cpu=CPU,
                  flags=FLAGS, game_flags=GAME_FLAGS, startup_flags=STARTUP_FLAGS,
                  variants=VARIANTS, opts=PROFILES, source_sha256=source_hashes,
                  linker=subprocess.check_output([*LD, "--version"], text=True).strip(),
                  compilers=[])
    output.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output.parent) as path:
        work = Path(path)
        obj, elf, script = (work / name for name in ("candidate.o", "candidate.elf", "placement.ld"))
        for cc in compilers:
            version = subprocess.check_output([*cc, "--version"], text=True).splitlines()[0]
            cpu_flag = "cortex_a57" if cc[-1] == "cc" else CPU
            print(version, flush=True)
            results = []
            for corpus, sources in corpora.items():
                corpus_flags = STARTUP_FLAGS if corpus == "startup" else GAME_FLAGS
                for variant, flags in VARIANTS.items():
                    for opt in PROFILES:
                        for path, samples in sources.items():
                            compile_object(cc, cpu_flag, opt, source_root / path, obj,
                                           extra_flags=(*corpus_flags, *flags))
                            if corpus == "game":
                                with object_functions(obj) as read:
                                    for s in samples:
                                        entry = image.base + s.rva
                                        resolve = target_lookup(db, "main", entry, s.symbol)
                                        raw, relocs = read(s.symbol)
                                        placed, records = place_branches(raw, relocs, entry, resolve)
                                        results.append(dict(corpus=corpus, source=path, variant=variant,
                                                            opt=opt, **score(s, raw, placed, records)))
                            else:
                                for s in samples:
                                    entry = image.base + s.rva
                                    placement_script(script, entry, (s.symbol,))
                                    definitions = [f"--defsym={name}={address:#x}"
                                                   for name, address in bindings.items() if name != s.symbol]
                                    subprocess.run([*LD, "-T", str(script), "-e", s.symbol, *definitions,
                                                    "-o", str(elf), str(obj)], check=True)
                                    placed, _ = object_function(elf, s.symbol, linked_at=entry)
                                    results.append(dict(corpus=corpus, source=path, variant=variant,
                                                        opt=opt, **score(s, placed, placed, [])))
            report["compilers"].append(dict(command=cc, version=version, cpu_flag=cpu_flag, results=results))
    output.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cc", action="append", type=shlex.split, required=True,
                        help="Clang invocation, repeated for each compiler, e.g. '/path/zig cc' or 'clang-19'")
    parser.add_argument("--db", type=Path, default=ROOT / "build/index.sqlite")
    parser.add_argument("--exefs", type=Path, default=ROOT / "ExeFS")
    parser.add_argument("--out", type=Path, default=ROOT / "build/clang-comparison.json")
    args = parser.parse_args()
    if not all(args.cc):
        parser.error("Each --cc option must contain a compiler command")
    with closing(sqlite3.connect(args.db.resolve().as_uri() + "?mode=ro", uri=True)) as db:
        compare(db, verified_image(db, args.exefs, "main"), args.cc, args.out)


if __name__ == "__main__":
    main()
