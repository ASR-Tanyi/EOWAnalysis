# Clang comparison for main

**Clang 17.0.6 was the closest with one profile across the ten game functions.** At `-O2 -mno-implicit-float` it matched 903 of 1,100 original bytes at the same offsets, with seven complete functions. Clang 18.1.6 tied that score when the optimization level could vary by function. These results support testing LLVM 17–18 code generation first. The original compiler build and flags are still unknown.

## Build evidence

The tested `main` NSO has build ID `9f221e1afa65ba5443e955158ab97da871e5e41f`. Its read-only data contains `SDK MW+Nintendo+NintendoSDK_gfx-20_5_1-Release` at `0x3071c20` and the same version on several NintendoWare libraries. Those strings identify the middleware SDK release. A scan of the decompressed `main` found no Clang version string.

Nintendo lists version 1.1.0 on June 3, 2025. LLVM announced 20.1.6 on May 29 and released 20.1.7 on June 13. The comparison includes upstream 20.1.6 as the newest public release by the game's update date and Clang 22.1.8 as a later comparison. [Nintendo update history](https://en-americas-support.nintendo.com/app/answers/detail/a_id/66454/) · [LLVM 20.1.6 announcement](https://discourse.llvm.org/t/llvm-20-1-6-released/86598) · [LLVM release schedule](https://llvm.googlesource.com/llvm-www/+/1c1fb372b9e339332c2a3a7a50a54c789ca9d0bf/index.html)

## Game functions

Each compiler used the same native-ABI C for five setters, a recursive tree cleanup, a coefficient writer, a registry lookup and two substate callbacks. The target was AArch64 with Cortex-A57 tuning. The sweep tested `-O1`, `-O2`, `-O3`, `-Os` and `-Oz` both with and without `-mno-implicit-float`. All builds used freestanding headers and the repository's common frame-pointer and section options. [Setters](../../matching/game/setters.c) · [Tree cleanup](../../matching/game/tree.c) · [Additional samples](../../matching/game/compiler_probes.c)

The score counts bytes that differ at the same offset and any extra or missing tail bytes. Direct branches are placed at verified `main` addresses before scoring. A byte-exact result requires an equal length and no pending relocations. The shared profile minimizes differing bytes across the whole set. The last column lets each function use its own best profile.

| Clang | Distribution | Best shared profile | Matching bytes | Differing bytes | Exact functions | Differing bytes per-function best |
| --- | --- | --- | ---: | ---: | ---: | ---: |
| 13.0.1 | Zig 0.9.1 | `-O2 -mno-implicit-float` | 653 | 451 | 4 / 10 | 451 |
| 15.0.7 | Zig 0.10.1.post1 | `-O2 -mno-implicit-float` | 653 | 451 | 4 / 10 | 451 |
| 16.0.6 | Zig 0.11.0 | `-O2 -mno-implicit-float` | 709 | 395 | 6 / 10 | 395 |
| **17.0.6** | Zig 0.12.1 | `-O2 -mno-implicit-float` | **903** | **197** | **7 / 10** | **197** |
| 18.1.6 | Zig 0.13.0 | `-O2 -mno-implicit-float` | 862 | 242 | 6 / 10 | **197** |
| 19.1.7 | Zig 0.14.1 | `-O2 -mno-implicit-float` | 794 | 310 | 6 / 10 | 265 |
| 20.1.2 | Zig 0.15.1 | `-O2 -mno-implicit-float` | 796 | 308 | 6 / 10 | 263 |
| 20.1.6 | Upstream LLVM | `-O2 -mno-implicit-float` | 775 | 329 | 5 / 10 | 292 |
| 22.1.8 | Zig 0.17.0.post0 | `-O3 -mno-implicit-float` | 706 | 398 | 6 / 10 | 353 |

The clamped setter at `0xbde10` first matches at 17.0.6 among the tested releases. The tree cleanup at `0x2362258` matches with 17.0.6 at `-O2` and with 18.1.6 at `-Os`. Under the winning shared profile, the remaining differences are 18 bytes in the coefficient writer, 144 in the registry lookup and 35 in the substate entry callback. The registry lookup computes population count with scalar shifts and masks in the NSO, which helps explain the improvement from `-mno-implicit-float`.

The six startup and CRT samples from `main` were scored separately after linking each at its original address with the same LLD 22.1.8. Their 824 original bytes gave a three-way best of 364 matching bytes and two exact functions with 17.0.6, 18.1.6 and 19.1.7. This group has limited power to distinguish those releases. The scores also depend on reconstructed source, optimization, target settings and the compiler distribution.

## Reproduce

Install the repository's rebuild dependencies and index the ExeFS. Install each Zig version into a separate directory or supply a native Clang executable. The upstream compiler in the table came from the LLVM 20.1.6 Linux x64 release. [LLVM release artifacts](https://github.com/llvm/llvm-project/releases/tag/llvmorg-20.1.6)

```sh
python -m pip install -r requirements-rebuild.txt
python tools/eow.py index
python -m pip install --target build/zig-0.12.1 'ziglang==0.12.1'
python -m pip install --target build/zig-0.13.0 'ziglang==0.13.0'
python tools/compare_clang.py \
    --cc 'build/zig-0.12.1/ziglang/zig cc' \
    --cc 'build/zig-0.13.0/ziglang/zig cc' \
    --cc '/path/to/LLVM-20.1.6-Linux-X64/bin/clang-20' \
    --cc 'python -m ziglang cc' \
    --out build/clang-comparison.json
```

Add one `--cc` per compiler to reproduce the full table. The JSON records compiler identities, source hashes, all profiles and per-function scores. The full run produced 1,440 measurements. [Comparison runner](../../tools/compare_clang.py)
