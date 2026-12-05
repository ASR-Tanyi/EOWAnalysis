# Frame scheduler and thread job rebuilds

This pass adds **23 native-ABI C reconstructions**, with **18 byte-exact matches** using Clang 17.0.6. It follows `nnMain` through the frame scheduler to `drain_frame_callback_queue`, the state registry dispatcher and the thread-local job queue. It also follows the worker constructor to the native thread entry and the shared promise-backed job methods. All offsets refer to `main` build `9f221e1afa65ba5443e955158ab97da871e5e41f`. [Frame call graph](../game/frame-scheduler.md) · [Previous main rebuilds](main.md)

The next pass rebuilds the top-level dispatcher and the handoff between the worker and the waiting thread. [Frame dispatch rebuilds](frame-dispatch.md)

## Queue and registry paths

`drain_frame_callback_queue` updates the registry, initializes the current thread's queue on first use and runs pending callbacks. A pop copies an inline callable or takes ownership of a heap pointer under the mutex. The runner invokes it after unlocking and destroys the local copy using the corresponding vtable slot. On thread exit, the queue destructor drains pending jobs before freeing the deque. [Queue C](../../matching/game/scheduler/thread_jobs.c) · [Callable swap C](../../matching/game/scheduler/callable.c)

The registry dispatcher retains the object while it checks the status slot and invokes the update slot. Completed objects are removed from the ordered tree and pointer hash before the removal callback receives a retained copy of the record. The post-iteration callback applies deferred changes. [Registry C](../../matching/game/state/registry.c)

`run_thread_callable_and_signal_completion` validates the future state, invokes the owned task and fulfills its promise. It then destroys the promise and the callable before deleting the payload. The queue's job invocation shares the same future checks, and its shared control block handles destruction when the final owner releases it. [Job C](../../matching/game/scheduler/frame_tasks.c)

| Function | Offset | Original → rebuilt bytes | Differing bytes |
| --- | ---: | ---: | ---: |
| `drain_frame_callback_queue` | `0x355070` | 228 → 136 | 220 |
| `dispatch_registered_game_state_updates` | `0x274ad00` | 764 → 704 | 451 |
| `run_one_thread_local_job` | `0x274ba80` | 556 → 452 | 494 |
| `enqueue_thread_local_job` | `0x5035b0` | 628 → 556 | 553 |
| `destroy_thread_local_job_queue` | `0x274ba20` | 96 → 96 | **0** |
| `destroy_callable_deque` | `0x331480` | 744 → 388 | 708 |
| `swap_callable_storage` | `0x35b60c` | 316 → 316 | **0** |
| `run_thread_local_job_and_signal_completion` | `0x503dcc` | 104 → 104 | **0** |
| `run_thread_callable_and_signal_completion` | `0x359138` | 168 → 168 | **0** |
| `destroy_thread_payload_callable` | `0x3591e0` | 64 → 64 | **0** |
| `destroy_shared_scheduler_job` | `0x358698` | 96 → 96 | **0** |
| `destroy_scheduler_job_control` | `0x358658` | 16 → 16 | **0** |
| `delete_scheduler_job_control` | `0x358668` | 48 → 48 | **0** |

## Callback table methods

The frame drain callback captures the service context and the post-iteration callback captures the registry. Their clone methods install the correct table and copy that pointer. Inline destruction returns immediately. Heap destruction and the deleting destructor free their respective allocations.

| Vtable slot | Frame queue callback at `0x3084a80` | Registry iteration callback at `0x3436ca8` | Bytes per function | Differing bytes |
| --- | ---: | ---: | ---: | ---: |
| `+0x08` · Deleting destructor | `0x355018` | `0x274affc` | 4 | **0** |
| `+0x10` · Heap clone | `0x35501c` | `0x274b000` | 52 | **0** |
| `+0x18` · Inline clone | `0x355050` | `0x274b034` | 24 | **0** |
| `+0x20` · Inline destruction | `0x355068` | `0x274b04c` | 4 | **0** |
| `+0x28` · Heap destruction | `0x35506c` | `0x274b050` | 4 | **0** |

## Verify

The runner compares bytes at the original function addresses after resolving branches and table references. The difference includes any unmatched tail. The deque C preserves block and callable destruction while simplifying the original iterator bookkeeping. TLS initialization uses the recovered offsets directly, so its addressing sequence differs from the linked original.

The original and rebuilt routines produced matching results in 44 AArch64 emulation cases covering callable swaps, pop and enqueue paths, block rollover, first-use TLS initialization, queue teardown, thread entry, promise errors and registry removal. The checks compared relevant memory fields and callback order. Allocators, OS services and selected callbacks were stubbed at their indexed addresses.

```sh
python -m pip install -r requirements-rebuild.txt
python -m pip install --target build/zig-0.12.1 'ziglang==0.12.1'
python tools/eow.py index
python tools/match_game.py
python tools/match_game.py main:run_one_thread_local_job main:swap_callable_storage --out build/thread-job-matches
```

The runner uses Clang and LLD 17.0.6. The selected profile, scores and relocated bytes for each function are under `build/game-matching` by default. [Build layout](../../matching/game/layout.json) · [Matching runner](../../tools/match_game.py)
