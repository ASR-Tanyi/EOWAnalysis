# Frame scheduler from nnMain

`nnMain` calls `queue_work_and_wait` at `0x361104` and `0x361164` with the scheduler at `0x34bd5f0`. The timing callable runs the nested scheduler at `0x34bd680`, which holds the frame callbacks registered during game initialization. All addresses are offsets in the `main` NSO. [Main entry](../nnMain.md) · [Root boot jobs](root-state.md)

## Task registration and dispatch

At `0x343474`, the timing callable captures the service context at `0x34bd4b0`. The registration at `0x343510` puts it in the top scheduler with the wrapper table at `0x3085490`. When `queue_work_and_wait` invokes a task at `0x357134`, the timing wrapper's slot `+0x30` leads to `invoke_timing_task_with_empty_future`. That wrapper invokes the captured timing callable through slot `+0x30` of `0x30849f0`, which resolves to `update_frame_timing_and_wait`. The timing routine writes the delta at `0x34d1960` and tail-calls `queue_work_and_wait` again with the service context plus `0x1d0`.

The nested scheduler uses `register_frame_task` to wrap each callable in table `0x30854d8` and register it with its ID and group value. The wrapper's invocation slot at `0x3085508` calls the enclosed task and writes an empty future. Three tasks have identifiable game roles.

| Registration | ID | Callable table | Invocation target |
| --- | ---: | --- | --- |
| `0x3435d0` | 0 | `0x3084a38` | `0x356b0c` · `submit_and_present_frame`. Submits a command handle and presents the selected NVN texture. |
| `0x343628` | 1 | `0x3084a80` | `0x355070` · `drain_frame_callback_queue`. Dispatches registered callbacks and executes pending jobs for the current thread. |
| `0x343680` | 2 | `0x3084ac8` | `0x354030` · `update_controller_input`. Polls the Npad state for each controller through `read_npad_state_by_style` and processes device state. |

After the current tasks and futures have been handled, `queue_work_and_wait` invokes its locally constructed callable at `0x3574fc`. The table `0x3085520` gives `apply_pending_scheduler_changes` at slot `+0x30`. That routine drains the pending change queue and applies insertions, removals and clears. It resets the scheduler's active byte at `+0x88`, which `queue_work_and_wait` set on entry.

## Job completion and wait

`queue_work_and_wait` collects the futures returned by tasks at `0x357134`. When there are futures to join, it constructs a wait job and appends it to the worker queue at `0x34cb518`. It notifies the worker at `0x3572f0`, then waits on the calling thread's condition variable. The caller runs local jobs through `run_one_thread_local_job` while it waits.

| Table slot | Function | Role |
| --- | --- | --- |
| `0x3085660` | `0x3580dc` · `run_scheduler_job_and_signal_completion` | The queued job invokes its packaged callable through slot `+0x28` and fulfills its promise. |
| `0x3085590` | `0x3581a0` · `wait_for_scheduler_task_futures` | The packaged callable joins the captured futures and posts a callback to the waiting thread. |
| `0x30855d0` | `0x358648` · `set_scheduler_wait_flag` | The completion callback sets the byte that `queue_work_and_wait` checks at `0x357380`. |

The global queue's worker group is constructed on demand at `0x357484`. Its indexed factory at `0x357560` builds the thread configuration, and `construct_worker_thread_group` starts the workers through `start_callable_thread`. The same group constructor serves the resource manager. [Scheduler assembly](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/357070/asm)
