# Main game rebuilds with Clang 17.0.6

The frame scheduler and state lifecycle pass adds **33 native-ABI C reconstructions**, with **26 byte-exact matches**. Four earlier compiler probes also run in this batch. The target is `aarch64-linux-musl` with Cortex-A57 tuning. Zig 0.12.1 supplies Clang and LLD 17.0.6. All reported addresses refer to build `9f221e1afa65ba5443e955158ab97da871e5e41f` of `main`. [Compiler comparison](clang.md) · [Frame call graph](../game/frame-scheduler.md)

The subsequent pass follows the frame scheduler into the state dispatcher and thread-local job queue. [Thread job rebuilds](thread-jobs.md)

The benchmark starts at `-O2 -mno-implicit-float` and sweeps optimization, scheduling, unwind and PIC settings for bodies with differences. Direct calls are placed using known function and import addresses. The linker resolves other references using the original virtual addresses recorded in the layout. Differing bytes include any unmatched tail. Each exact result has the original size and zero pending relocations. [Build and placement inputs](../../matching/game/layout.json)

## Frame scheduler

| Function | Address | Original → rebuilt bytes | Differing bytes |
| --- | --- | ---: | ---: |
| `notify_worker_manager_for_frame` | `0x352080` | 56 → 60 | 41 |
| `abort_empty_callable` | `0x356aa0` | 20 → 20 | **0** |
| `update_frame_timing_and_wait` | `0x356f58` | 268 → 268 | 180 |
| `run_scheduler_job_and_signal_completion` | `0x3580dc` | 104 → 104 | **0** |
| Future-state abort | `0x358150` | 20 → 20 | **0** |
| `set_scheduler_wait_flag` | `0x358648` | 16 → 16 | **0** |
| `invoke_thread_payload_callable` | `0x359358` | 32 → 32 | **0** |
| `invoke_notification_worker_callable` | `0x2746a24` | 8 → 8 | **0** |

The timing routine converts steady-clock nanoseconds to seconds through integral microseconds. It clamps the frame delta, publishes the elapsed time and reciprocal, and stores the 60 Hz scale to four locations with release ordering before invoking the nested scheduler. The remaining byte differences include instruction order and register allocation. [Frame timing C](../../matching/game/scheduler/frame_timing.c) · [Frame callbacks C](../../matching/game/scheduler/frame_tasks.c)

## State lifecycle and type dispatch

| Function | Address | Original → rebuilt bytes | Differing bytes |
| --- | --- | ---: | ---: |
| `destroy_main_game_state` | `0x165acf0` | 4 → 4 | **0** |
| `delete_main_game_state` | `0x165acf4` | 36 → 36 | **0** |
| State registration subobject accessor | `0x165ad18` | 8 → 8 | **0** |
| `get_game_state_status_byte` | `0x165ad20` | 8 → 8 | **0** |
| Zero registration tag | `0x165b5d8` | 8 → 8 | **0** |
| `destroy_root_game_state` | `0x169c42c` | 4 → 4 | **0** |
| `delete_root_game_state` | `0x169c430` | 36 → 36 | **0** |
| `update_title_substate` | `0x16b8778` | 192 → 192 | 2 |
| `destroy_title_game_state` | `0x16b88bc` | 4 → 4 | **0** |
| `delete_title_game_state` | `0x16b88c0` | 36 → 36 | **0** |
| `update_title_game_state` | `0x16b88e4` | 12 → 12 | **0** |
| `finalize_title_game_state` | `0x16b9420` | 108 → 108 | **0** |
| `release_title_game_state_members` | `0x16ba4b0` | 212 → 212 | **0** |
| `get_main_game_state_type` | `0x165b580` | 88 → 88 | **0** |
| `get_root_game_state_type` | `0x169d1f4` | 88 → 88 | **0** |
| `get_title_game_state_type` | `0x16b89c8` | 88 → 88 | **0** |
| `matches_main_game_state_type` | `0x165b4a8` | 216 → 204 | 179 |
| `matches_root_game_state_type` | `0x169d11c` | 216 → 204 | 179 |
| `matches_title_game_state_type` | `0x16b88f0` | 216 → 204 | 178 |

The Title update differs in the two destination register fields of the final floating-point loads. Its callback sequence and 192-byte extent match. Each type getter reproduces the guarded token initialization and return. In the type predicates, the compiled code keeps the input token in a callee-saved register across guard calls. The original saves it in a stack slot on those paths. [Lifecycle C](../../matching/game/state/lifecycle.c) · [Type methods C](../../matching/game/state/types.c) · [Title cleanup C](../../matching/game/state/title_cleanup.c)

## Registry and graphics

| Function | Address | Original → rebuilt bytes | Differing bytes |
| --- | --- | ---: | ---: |
| `detach_runtime_object_hash_entry` | `0x274aa90` | 340 → 340 | 164 |
| `erase_runtime_object_tree_node` | `0x274abf0` | 268 → 268 | **0** |
| `finish_nvn_queue` | `0x32ca20` | 20 → 20 | **0** |
| `abort_cubemap_vector_length` | `0x235ef7c` | 20 → 20 | **0** |
| `abort_cubemap_slot_out_of_range` | `0x235ff08` | 20 → 20 | **0** |
| Coefficient slot bounds abort | `0x275c0a8` | 20 → 20 | **0** |

Tree removal returns the next in-order node, calls the red-black unlink routine and releases the two shared control blocks before deleting the node. The hash removal follows the stored predecessor links, repairs affected buckets and returns ownership of the detached node. The NVN wrapper matches after the linker places its procedure-pointer reference at `0x3487980`. [Registry C](../../matching/game/state/registry.c) · [NVN queue C](../../matching/game/graphics/queue.c) · [Bounds handlers C](../../matching/game/lighting/bounds.c)

## Earlier compiler probes

| Function | Address | Original → rebuilt bytes | Differing bytes |
| --- | --- | ---: | ---: |
| `enter_title_substate` | `0x16b86d4` | 164 → 164 | 35 |
| `leave_title_substate` | `0x16b8838` | 112 → 112 | **0** |
| `find_runtime_object_by_pointer` | `0x2749f50` | 292 → 260 | 144 |
| `write_cubemap_sh_coefficients` | `0x275d5bc` | 304 → 304 | 18 |

The original and rebuilt routines produced the same final memory contents and callback traces in 22 AArch64 emulation cases covering Title updates, frame timing and both registry removal functions. The cases included pending Title transitions, frame delta clamping, removal from power-of-two and non-power-of-two bucket counts, and shared-reference release. External callbacks were stubbed at the compared call addresses.

## Reproduce

```sh
python -m pip install -r requirements-rebuild.txt
python -m pip install --target build/zig-0.12.1 'ziglang==0.12.1'
python tools/eow.py index
python tools/match_game.py
python tools/match_game.py main:erase_runtime_object_tree_node --out build/registry-match
```

The runner writes the selected profile and all attempted scores to `build/game-matching/report.json`. The directory named for each function's RVA contains `diff.txt`, its original and rebuilt assembly and bytes, plus relocation details. Use `--zig` to supply an existing Zig 0.12.1 executable. [Matching runner](../../tools/match_game.py)
