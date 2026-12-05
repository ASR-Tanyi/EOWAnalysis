# Frame dispatch and scheduler futures

This pass adds **34 native-ABI C reconstructions**, with **31 byte-exact matches** using Clang 17.0.6.

The `nnMain` frame loop calls `queue_work_and_wait` at `0x361104` and `0x361164`. It traverses groups in tree order and invokes every task in the group's hash-table list. Each task replaces its stored future with the result written through `x8`. When a group has futures to join, the scheduler sends a wait job to the worker queue and drains jobs on the calling thread until the completion byte is set. The group mutex covers traversal and is released before the pending-change callback runs. [Frame call graph](../game/frame-scheduler.md) · [Dispatcher C](../../matching/game/scheduler/frame_dispatch.c)

```mermaid
flowchart TD
    Lock["Lock task groups"] --> Next{"Next task group?"}
    Next -->|Yes| Invoke["Invoke group callbacks"]
    Invoke --> Pending{"Futures pending?"}
    Pending -->|Yes| Wait["Queue worker wait job"]
    Wait --> Drain["Drain local jobs until completion"]
    Drain --> Next
    Pending -->|No| Next
    Next -->|No| Apply["Unlock and apply changes"]
```

The worker joins nonempty futures with `future<void>::get` at `0x358354`. It posts a packaged completion to the caller's queue. The caller runs that job through `run_wait_completion_job`, whose inner callback sets the completion byte with release ordering. The frame and timing wrappers both invoke a void callable and then initialize an empty future in the `x8` result slot. Their C signatures use Clang's indirect-result annotation to preserve that ABI. [Wait C](../../matching/game/scheduler/frame_wait.c) · [Future wrapper C](../../matching/game/scheduler/future_wrappers.c)

## Deferred changes

The post-dispatch callback at `0x3593d0` removes each `0x50`-byte change record under the change mutex and dispatches it after unlocking. The record carries the task ID at `+0x00`, the callable at `+0x10`, the group at `+0x40` and the operation at `+0x44`. The jump table at `0x28d5594` identifies all four operations. [Pending changes C](../../matching/game/scheduler/pending_changes.c)

| Operation | Branch target | Effect |
| ---: | ---: | --- |
| 0 | `0x359788` | Insert the supplied callback in the requested group. |
| 1 | `0x3597a4` | Remove the task by ID and destroy the returned future and callable. |
| 2 | `0x3597d8` | Clear the group tree and restore its empty sentinel. |
| 3 | `0x359804` | Remove the task by ID, move its callable to the requested group and destroy the old future. |

## Rebuild results

| Function | Offset | Original → rebuilt bytes | Differing bytes |
| --- | ---: | ---: | ---: |
| `queue_work_and_wait` | `0x357070` | 1256 → 1132 | 1133 |
| `wait_for_scheduler_task_futures` | `0x3581a0` | 484 → 436 | 263 |
| `run_wait_completion_job` | `0x3585bc` | 104 → 104 | **0** |
| `apply_pending_scheduler_changes` | `0x3593d0` | 1440 → 1268 | 1259 |
| `invoke_worker_thread_factory` | `0x358e00` | 184 → 184 | **0** |
| `finalize_scheduler_worker_group` | `0x33133c` | 8 → 8 | **0** |

Every function in the following tables matches byte for byte. The packaged wait and completion tables share the destructor at `0x358164`.

| Vtable slot | Frame wrapper `0x30854d8` | Timing wrapper `0x3085490` | Bytes per function |
| --- | ---: | ---: | ---: |
| `+0x00` · Destructor | `0x356844` | `0x356cb0` | 64 |
| `+0x08` · Deleting destructor | `0x356884` | `0x356cf0` | 96 |
| `+0x10` · Heap clone | `0x3568e4` | `0x356d50` | 124 |
| `+0x18` · Inline clone | `0x356960` | `0x356dcc` | 116 |
| `+0x20` · Inline destruction | `0x3569d4` | `0x356e40` | 52 |
| `+0x28` · Heap destruction | `0x356a08` | `0x356e74` | 84 |
| `+0x30` · Invoke and return empty future | `0x356a5c` | `0x356ec8` | 56 |

| Vtable slot | Task wait table `0x3085568` | Wait completion table `0x30855a8` | Bytes per function |
| --- | ---: | ---: | ---: |
| `+0x00` · Destructor | `0x358164` | `0x358164` | 4 |
| `+0x08` · Deleting destructor | `0x358168` | `0x358624` | 4 |
| `+0x10` · Copy capture | `0x35816c` | `0x358628` | 32 and 24 |
| `+0x18` · Inline destruction | `0x35818c` | `0x358640` | 4 |
| `+0x20` · Heap destruction | `0x358190` | `0x358644` | 4 |

| Vtable slot | Pending-change table `0x3085520` | Bytes |
| --- | ---: | ---: |
| `+0x08` · Deleting destructor | `0x359378` | 4 |
| `+0x10` · Heap clone | `0x35937c` | 52 |
| `+0x18` · Inline clone | `0x3593b0` | 24 |
| `+0x20` · Inline destruction | `0x3593c8` | 4 |
| `+0x28` · Heap destruction | `0x3593cc` | 4 |

## Verify

All offsets refer to `main` build `9f221e1afa65ba5443e955158ab97da871e5e41f`. The runner uses Clang and LLD 17.0.6 and places branches and data references at known original addresses. The byte difference includes any unmatched tail. The larger functions use the recovered TLS offsets and direct deque indexing in C, so their compiler output has a different instruction sequence.

The original and rebuilt routines matched in 44 AArch64 emulation cases. The cases covered ordered group traversal, empty and nonempty futures, lazy worker creation, condition-variable wakeups, deferred operations and deque rollover, and inline and heap-backed callable lifetimes. Scheduler state and callback order were compared with external calls stubbed at their original addresses.

```sh
python -m pip install -r requirements-rebuild.txt
python -m pip install --target build/zig-0.12.1 'ziglang==0.12.1'
python tools/eow.py index
python tools/match_game.py main:queue_work_and_wait main:wait_for_scheduler_task_futures main:apply_pending_scheduler_changes
```

The runner writes the chosen compiler profile, original and rebuilt binaries, disassembly and relocation details to `build/game-matching`. Run it without selectors to rebuild all registered functions. [Build layout](../../matching/game/layout.json) · [Previous thread job rebuilds](thread-jobs.md)
