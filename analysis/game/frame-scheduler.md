# Frame scheduler from nnMain

`nnMain` calls `queue_work_and_wait` at `0x361104` and `0x361164` with the scheduler at `0x34bd5f0`. The timing callable runs the nested scheduler at `0x34bd680`, which holds the frame callbacks registered during game initialization. All addresses are offsets in the `main` NSO. [Main entry](../nnMain.md) · [Root boot jobs](root-state.md)

## Task registration and dispatch

At `0x343474`, the timing callable captures the service context at `0x34bd4b0`. The registration at `0x343510` puts it in the top scheduler with the wrapper table at `0x3085490`. When `queue_work_and_wait` invokes a task at `0x357134`, the timing wrapper's slot `+0x30` leads to `invoke_timing_task_with_empty_future`. That wrapper invokes the captured timing callable through slot `+0x30` of `0x30849f0`, which resolves to `update_frame_timing_and_wait`. The timing routine writes the delta at `0x34d1960` and tail-calls `queue_work_and_wait` again with the service context plus `0x1d0`.

The nested scheduler uses `register_frame_task` to wrap each callable in table `0x30854d8` and register it with its ID and group value. The wrapper's invocation slot at `0x3085508` calls the enclosed task and writes an empty future. The table follows registration order and lists the relocated target at slot `+0x30` of each enclosed callable.

| Registration | ID | Group | Callable table | Target and observed behavior |
| --- | ---: | --- | --- | --- |
| `0x3435d0` | 0 | `0x0` | `0x3084a38` | `0x356b0c` · `submit_and_present_frame`. Submits a command handle and presents the selected NVN texture. |
| `0x343628` | 1 | `0x4e20` | `0x3084a80` | `0x355070` · `drain_frame_callback_queue`. Updates registered states and runs pending jobs for the current thread. |
| `0x343680` | 2 | `0x61a8` | `0x3084ac8` | `0x354030` · `update_controller_input`. Polls Npad state through `read_npad_state_by_style`. |
| `0x3436d8` | 4 | `0x7530` | `0x3084b10` | `0x353c70` · Processes a retained object and calls the shared routines at `0x2722a20` and `0x2731580` with service subobjects `+0x548` and `+0x180`. |
| `0x343730` | 6 | `0x7ef4` | `0x3084b58` | `0x353710` · Walks retained records and calls the same routines as task 4 with service subobjects `+0x5d8` and `+0x220`. |
| `0x343788` | 7 | `0x86c4` | `0x3084ba0` | `0x352f40` · Calls `0x21d03a0` and `0x4240c0` before walking and releasing retained records. |
| `0x3437e0` | 8 | `0x88b8` | `0x3084be8` | `0x352680` · Retains the active Main scene component at `0x3526e0` and can allocate a buffer at `0x352830`. |
| `0x343838` | 13 | `0x9c40` | `0x3084c30` | `0x352110` · Uses the frame delta to update interpolation weights at `0x3521ec` and `0x352208`. |
| `0x343890` | 16 | `0xbea0` | `0x3084c78` | `0x352080` · `notify_worker_manager_for_frame`. Sets a manager flag and notifies its condition variable when both service flags are clear. |
| `0x3438e8` | 14 | `0xabe0` | `0x3084cc0` | `0x350350` · Processes shared records and can free unit-heap entries at `0x351560` and `0x351710`. |
| `0x343940` | 3 | `0x6d60` | `0x3084d08` | `0x350288` · `run_frame_ui_resource_updates`. Initializes the font registry on demand and tail-calls `update_ui_resource_registry`. |

The Main state initializer adds a dynamically numbered task in group `0x927c` at `0x165c00c`. `register_scheduled_task_by_id` reserves the ID before placing the callback in the group or appending a deferred insert. `unregister_async_request` removes the reservation and either extracts the committed callback and future or appends a deferred remove. `nnMain` calls it at `0x361358`. [Main initialization](post-logo-states.md#main-initialization-and-updates) · [Task registration rebuilds](../matching/task-registration.md)

After the current tasks and futures have been handled, `queue_work_and_wait` invokes its locally constructed callable at `0x3574fc`. The table `0x3085520` gives `apply_pending_scheduler_changes` at slot `+0x30`. That routine drains insert, remove, clear and change-group operations and clears the scheduler's active byte at `+0x88`, which `queue_work_and_wait` set on entry. [Frame dispatch rebuilds](../matching/frame-dispatch.md)

## Registered game state updates

Frame task 1 captures the service context at `0x34bd4b0` at `0x34360c`. Its invocation routine adds `0x38` to that context and calls `dispatch_registered_game_state_updates` at `0x355084`. The resulting address, `0x34bd4e8`, is the registry passed to `register_tracked_runtime_object` by all three state factories.

On immediate insertion, the registry puts the object and shared control block at node `+0x48/+0x50` at `0x2749d50`. If iteration is active, it queues the change through `enqueue_runtime_object_registry_change`. The dispatcher walks the ordered nodes and loads the same pair at `0x274ad88`. It checks status through slot `+0x18` at `0x274adb8`. The vtable displacement read from `-0x30` is zero for these three receivers, so the status method reads state byte `+0x68` directly.

| Receiver | Factory registration | Update slot used at `0x274adcc` |
| --- | --- | --- |
| Root | `0x34525c` | `0x3269650` → `0x169c460` · `update_root_cubemap_lighting` |
| Title | `0x16a1aa4` | `0x3269f60` → `0x16b88e4` · `update_title_game_state` |
| Main | `0x16a2804` | `0x32680b8` → `0x165ad30` · `update_main_game_state` |

When bit 0 of the status is clear, `0x274adcc` calls slot `+0x20` of the object's primary table and `0x274ade4` checks status again. A set bit before or after the update leads to `erase_runtime_object_tree_node` at `0x274ae48` and removal of the matching pointer entry from the hash table. After iteration, the callable table at `0x3436ca8` supplies `apply_deferred_runtime_object_changes` through slot `+0x30`, which the dispatcher calls at `0x274afa8`. [Dispatcher assembly](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/274ad00/asm)

## Job completion and wait

`queue_work_and_wait` walks the ordered task groups under the scheduler mutex and collects the futures returned by each group's tasks at `0x357134`. When a group produces futures, it constructs a wait job and appends it to the worker queue at `0x34cb518`. It notifies the worker at `0x3572f0`, then waits on the calling thread's condition variable. The worker joins the group's futures and posts a completion job back to the caller. `run_one_thread_local_job` runs that completion and any other queued callbacks while the caller waits.

| Table slot | Function | Role |
| --- | --- | --- |
| `0x3085660` | `0x3580dc` · `run_scheduler_job_and_signal_completion` | The queued job invokes its packaged callable through slot `+0x28` and fulfills its promise. |
| `0x3085590` | `0x3581a0` · `wait_for_scheduler_task_futures` | The packaged callable joins the captured futures and posts a callback to the waiting thread. |
| `0x3085618` | `0x3585bc` · `run_wait_completion_job` | The waiting thread invokes the packaged completion and fulfills its promise. |
| `0x30855d0` | `0x358648` · `set_scheduler_wait_flag` | The completion callback sets the byte that `queue_work_and_wait` checks at `0x357380`. |

The global queue's worker group is constructed on demand at `0x357484`. Its indexed factory at `0x357560` builds the thread configuration, and `construct_worker_thread_group` starts the workers through `start_callable_thread`. The same group constructor serves the resource manager. [Scheduler assembly](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/357070/asm)

The job invocation and promise completion at `0x3580dc`, the release-store completion callback at `0x358648` and the registry tree removal at `0x274abf0` rebuild byte-for-byte with Clang 17.0.6. [Main game rebuilds](../matching/main.md)

## Thread-local queue

Frame task 1 reads the thread pointer register after dispatching state updates. The queue starts at thread pointer `+0x10` and its initialization guard is at `+0xa0`. First use sets the owner thread, initializes the mutex and condition variable, and registers `destroy_thread_local_job_queue` at `0x355138`. Ordinary frame dispatch and thread exit both drain the queue through `run_one_thread_local_job`. [Frame task assembly](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/355070/asm)

`enqueue_thread_local_job` copies its input callable into a promise-backed job and appends it under the queue mutex. Table `0x3445380` supplies `run_thread_local_job_and_signal_completion` at slot `+0x30`. The queue runner removes a `0x30`-byte entry, unlocks the queue, increments the active-job count and invokes the callable. It decrements the count before destroying the local copy. Each deque block holds 85 entries. [Queue assembly](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/274ba80/asm) · [Thread job rebuilds](../matching/thread-jobs.md)
