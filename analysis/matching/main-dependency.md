# Main scheduled dependency

The Main initializer registers group `0x927c` at `main+0x165c00c`. Slot `+0x30` of its callable table at `0x312abb8` invokes `update_main_scheduled_dependency`. The callback uses the service captured at `+0x08` and always writes an empty future through `x8`, including when the update gate is closed. All offsets below refer to `main` build `9f221e1afa65ba5443e955158ab97da871e5e41f`. [Main state analysis](../game/post-logo-states.md#main-initialization-and-updates) · [Callback assembly](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/c39db0/asm)

## Dependency selection and weights

The callback acquires the primary handle at service `+0x20` through its virtual slot `+0x18`. If its target has type bits `0x20000007` under mask `0x60000007`, the selector checks alternate slots `+0x40`, `+0x38`, `+0x30`, and `+0x28` in that order. It acquires each non-null candidate through slot `+0x30` and retains the first match. The caller reacquires that handle, then drops the retention even if the target has become unavailable in the meantime.

The packed word at handle `+0x10` uses different increments for selection (`0x100`), update (`0x1000000`), and retention (`0x100000000`). Releasing the last update reference also clears bit 56. The two masks at `0xc3a274` and `0xc3a294` gate the virtual calls at `+0x68` and `+0x08`, respectively. [Selector assembly](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/c3a3b0/asm)

When the alternate is still available, the callback copies its `+0x150` update fields into the primary target. The update either applies values immediately or advances interpolation, first with zero elapsed time after the copy and then with the frame delta. The Main state type check and its bytes at `+0x280`, `+0x289`, and `+0x28a` determine the enable bit passed to four weight slots.

| Slot offsets in the primary target | Effect |
| --- | --- |
| `+0x5a0`, `+0x670` | On an enable change, send the configured float or zero through virtual slot `+0x100`. While a tween is active, advance its weight by rate times frame delta and clamp it at the target. |
| `+0x740`, `+0x800` | Apply the same enable-change write. Update the slot's enable byte when the target accepts the write. |

The following callees have reviewed labels based on their bodies and call sites. The two dependency classes and the ownership operations behind the indirect calls remain unnamed.

| Callee | Evidence |
| --- | --- |
| `advance_dependency_interpolation` at `0xc35fa0` | Derives an interpolation factor with `powf` and applies the result to the object returned by a callable. |
| `apply_dependency_values_immediately` at `0xc36540` | Copies the current values into the callable result and updates selected fields according to controller flags. |
| `copy_dependency_update_fields` at `0xc37b20` | Copies flags, scalar fields and a `0xf0`-byte block before updating the destination. |
| `apply_dependency_blend_to_indexed_entries` at `0xc46c90` | Interpolates from four floats at `+0xd8` through `+0xe4` and writes scaled weights to matching entries in a 128-entry table. |

## Verify

The reconstructed bodies use the original calling convention. The comparison uses Clang and LLD 17.0.6 with direct branches and global references placed at their original addresses. [C source](../../matching/game/state/main_task.c) · [Build layout](../../matching/game/layout.json)

| Function | Offset | Original → rebuilt bytes | Differing bytes |
| --- | ---: | ---: | ---: |
| `update_main_scheduled_dependency` | `0xc39db0` | 1528 → 1232 | 1385 |
| `select_main_dependency_alternate` | `0xc3a3b0` | 1092 → 720 | 898 |
| `update_dependency_weight_with_tween` | `0xc46f30` | 1080 → 532 | 1039 |
| `update_dependency_weight` | `0xc47370` | 544 → 288 | 510 |

The original and rebuilt routines matched in 62 AArch64 emulation cases with external callees stubbed. The checks compared memory changes and call order for alternate priority, reference transitions and destruction, unavailable targets, warm and cold runtime guards, and tween clamping. The six previously rebuilt lifetime methods still match byte for byte.

```sh
python tools/eow.py index
python tools/match_game.py main:update_main_scheduled_dependency main:select_main_dependency_alternate \
    main:update_dependency_weight_with_tween main:update_dependency_weight
```
