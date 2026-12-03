# Main entry call graph

`nnMain` starts at `main+0x360b70` in build `9f221e1afa65ba5443e955158ab97da871e5e41f`. Its 160 direct calls reach 32 functions in the game module and 29 import stubs. Each game-module callee has a reviewed name. The entry also has 80 register calls. Addresses below are offsets from the start of `main`. [Assembly](nnMain.asm) · [Static graph](nnMain.graph.tsv.gz) · [Name evidence](function-labels.json)

## Execution phases

On the first notification setup path, `nnMain` enables operation-mode, performance-mode and resume notifications and starts the worker at `0x360dbc`. It allocates 80 MiB at `0x360e10`. The graphics setup uses 64 MiB for the graphics allocator, 8 MiB for the devtools allocator and 8 MiB for `nv::InitializeGraphics`.

```mermaid
flowchart TD
    Setup["Set up notifications and graphics"] --> Init["Initialize game subsystems"]
    Init --> Status{"Root status byte"}
    Status -->|Zero| Work["Dispatch frame work"]
    Work --> Status
    Status -->|Nonzero| Last["Dispatch final frame work"]
    Last --> Cleanup["Release game subsystems"]
    Cleanup --> Time["Finalize time service"]
    Time -->|Success| Init
    Time -->|Error| Abort["Report SDK abort"]
```

`initialize_game_subsystems` initializes time and performance settings, mounts the ROM, configures account and input services, and sets up graphics, audio and game resources. Back in `nnMain`, the path through `0x3610dc` presents a pending texture and finishes the graphics queue. While byte `+0x68` of Root is zero, `nnMain` calls `queue_work_and_wait` at `0x361164` and publishes a clamped or zero frame delta. A nonzero byte follows the branch at `0x36115c` to the call at `0x361104` before teardown. Both calls pass the scheduler at `0x34bd5f0`.

The teardown path starts at `0x361230`, releases the resource and graphics services, then unmounts the ROM at `0x3629b8`. ROM teardown leads to `nn::time::Finalize` at `0x361008`. A successful result reaches game initialization again through `0x361014`. A nonzero result reaches `nn::diag::detail::AbortImpl` at `0x362c74`.

## Root game state

At `0x34506c`, `initialize_game_subsystems` installs the table at `0x3269630` on a newly allocated game-state object. At `0x3451fc` it invokes the method in slot `+0x48` on that object. It calls slot `+0x38` next and passes the returned ID alongside the string `GameStateFactory::Create()` at `0x34525c`. At `0x3452a4` it publishes the object and its shared control block at `0x34bd718`.

| Slot offset | Relocated address | Observed role |
| --- | --- | --- |
| `+0x38` | `0x165b5d8` | Returns 0, which the factory passes as the object's registry tag. |
| `+0x40` | `0x169d24c` | Writes the name view `Root` and its length to the result pointer in `x8`. |
| `+0x48` | `0x169d260` | Initializes the Root state. It calls `load_resource_by_path` for actor profiles, shared textures, boot UI and fonts. |
| `+0x50` | `0x169f410` | Finalizes the Root state and releases its service objects and resources. |

The initialization call at `0x169d3b4` passes `actor/ActorProfile.apd` to the loader in a path view. The same routine sets up `ui/Boot.arc` and calls the loader for `ui/Heading.bffnt` at `0x169dc64`. The loader takes a result object in `x0`, the resource manager in `x1` and the path view in `x2`. Its asynchronous path allocates a promise-backed job and signals the resource-worker condition variable at `0x2736be8`. [Root lifecycle and boot call graph](game/root-state.md)

Game initialization also registers the callable at `0x30849f0` with the scheduler at `0x343510`. Its relocated invocation slot `+0x30` reaches `update_frame_timing_and_wait`, which samples the steady clock and passes a nested queue to `queue_work_and_wait`. The callable built at `0x3435c0` uses table `0x3084a38`. Its corresponding slot reaches `submit_and_present_frame`, which submits an NVN command handle and calls the same window-presentation routine used by `nnMain`. [Frame scheduler and worker completion](game/frame-scheduler.md)

Frame task 1 reaches `dispatch_registered_game_state_updates`. Its call through slot `+0x20` at `0x274adcc` can reach Root lighting, the Title substate controller or the Main update, depending on the registered object. The Root boot continuation selects Title or Main and inserts the child into this registry. [State dispatch](game/frame-scheduler.md#registered-game-state-updates) · [Title and Main lifecycle and jobs](game/post-logo-states.md)

## Direct game-module callees

The table follows the first call site for each callee. Repeated calls share a row. The import stubs in the assembly use their linked symbol names.

| Call sites | Callee | Inferred purpose |
| --- | --- | --- |
| `0x360dbc` | `0x359018` · `create_and_start_thread` | Allocates the OS thread and aligned stack, applies a core mask when supplied and starts it. |
| `0x360df4` | `0x27474a4` · `stop_notification_worker` | Disables notifications, signals the stop event and joins the old worker. |
| `0x361024` | `0x33a560` · `initialize_game_subsystems` | Initializes platform and game services, then creates the Root state. |
| `0x3610dc` | `0x32ca34` · `present_nvn_window_texture` | Updates the window's present interval when needed and presents a texture on the queue. |
| `0x3610e4` | `0x32ca20` · `finish_nvn_queue` | Finishes the queue through the resolved `nvnQueueFinish` procedure slot. |
| `0x361104`, `0x361164` | `0x357070` · `queue_work_and_wait` | Collects task futures and signals a promise-backed wait job. |
| `0x361358`, `0x361878` | `0xc3bda0` · `unregister_async_request` | Removes a tracked integer ID from a locked registry and dispatches follow-up work. |
| `0x361b04` | `0x18603a0` · `finalize_locale_resources` | Shuts down the locale object and unregisters its three providers. |
| `0x361b10` | `0x3458b0` · `get_or_create_worker_manager` | Returns the singleton worker manager, initializing its records and buffers on demand. |
| `0x361b38` | `0x2707990` · `wake_and_dispose_worker` | Wakes the worker and releases its state after joining. |
| `0x361b60`, `0x361b70` | `0x273eca0` · `unregister_resource_provider` | Removes a provider and associated records using a 16-byte key. |
| `0x361bf0` | `0x6126a0` · `finalize_audio_manager` | Releases the audio manager's resources and clears its initialized flag. |
| `0x361ca4`, `0x3626b8` | `0x2771c20` · `remove_registered_callback_by_id` | Erases a callable record under the registry's recursive mutex. |
| `0x361d7c` | `0x8e058` · `dispatch_font_subobject_cleanup` | Passes two font subobject pointers to the callback supplied in `x1`. |
| `0x361da4` | `0x8dba0` · `finalize_scalable_font_resources` | Releases font work buffers and finalizes the scalable font engine. |
| `0x361e08` | `0x15891f0` · `find_locked_font_resource_by_id` | Returns a scoped result containing the retained match and a held lock. |
| `0x361e30`, `0x361ec0` | `0x267f040` · `release_font_slot_by_id` | Releases the matching slot's backing allocation and marks the slot unused. |
| `0x361e84`, `0x361ed0` | `0x267f2f0` · `unregister_font_resource` | Unlinks the object's font registry nodes and releases their references. |
| `0x362274` | `0x28311a0` · `finalize_font_resource_context` | Clears font resource lists and providers and finalizes the context's allocator. |
| `0x362300` | `0x26a1ab0` · `destroy_font_resource_cache` | Releases shared handles and owned buffers from the font cache. |
| `0x362418` | `0x360050` · `release_reference_counted_members` | Releases and clears reference-counted fields. |
| `0x36242c` | `0x2819640` · `finalize_resource_context` | Cleans up owned interfaces and resources before the context allocation is freed. |
| `0x362454` | `0x331350` · `signal_and_join_worker` | Sets the worker's stop state and joins it. |
| `0x36249c` | `0x2362258` · `delete_binary_tree` | Deletes the two child subtrees before deleting the node. |
| `0x3625e4` | `0x35b60c` · `swap_callable_storage` | Swaps inline or heap-backed callable storage. |
| `0x362870` | `0x2756830` · `finalize_graphics_and_display` | Releases graphics resources, destroys the display layer and closes the display service. |
| `0x362914` | `0x27360c0` · `stop_resource_workers_and_release_registry` | Stops both groups of resource workers and releases their manager's registry. |
| `0x3629ec`, `0x362bfc`, `0x362c44` | `0x33a1f0` · `construct_runtime_service_context` | Constructs guarded service instances with embedded mutexes and collections. |
| `0x362a04`, `0x362a40`, `0x362a7c`, `0x362ac4`, `0x362b0c`, `0x362b50`, `0x362b90`, `0x362bd0`, `0x362c14`, `0x362c5c` | `0x1d0` · `register_module_atexit` | Records the destructor, object and DSO handle for a guarded static object. |
| `0x362aac` | `0x611d94` · `construct_audio_manager` | Constructs the static audio object later used by the audio initializer and shutdown routines. |
| `0x362af4` | `0x267aa60` · `construct_font_resource_registry` | Constructs the registry backing the fixed-size font slots. |
| `0x362b38`, `0x362b78`, `0x362bb8` | `0x283155c` · `construct_font_resource_context` | Initializes the font context's resource lists, allocator and thread state. |

## Callback paths

The receiver, relocated table and pointer stores give the following paths. Entries that replace an old object take the cleanup branch only when that object is present.

| Site | Destination or role | Evidence |
| --- | --- | --- |
| `0x360dd4` | Delete the previous thread wrapper through slot `+8`. | `0x360bd0` clears the field at object `+0x28`. `0x360dc0` reloads the field after the thread-start call and `0x360dc8` checks for null. The new wrapper installed at `0x360dc4` has table `0x34482e0`, whose slot `+8` resolves to `delete_thread_wrapper` at `0x33a0c0`. The old receiver's table on the taken branch is still open. |
| `0x3590a0` → `0x359180` | `run_notification_worker` via `run_thread_callable_and_signal_completion`. | `CreateThread` receives entry `0x359138`. `nnMain` installs table `0x3436810` on the payload, with the function `0x27467fc` and receiver stored at `+8` and `+0x10`. Its slot `+0x28` resolves to `0x2746a24`, which tail-calls the captured function. |
| `0x360e88` | Delete an old graphics allocator pair. | The call uses the deleter at `0x34cadf8`. `nnMain` writes `0x2759588` there at `0x360e9c`. The graphics allocation callbacks use the same deleter during their lazy initialization. |
| `0x3451fc` | `initialize_root_game_state`. | The freshly constructed receiver has table `0x3269630`. The relocated slot at `0x3269678` gives `0x169d260`. |
| `0x32ca70`, `0x32ca90` | `nvnWindowGetPresentInterval`, `nvnWindowSetPresentInterval`. | The NVN loader stores the lookup results at `0x328cdc` and `0x328cf8`. The relocated references lead to slots `0x3487a18` and `0x3487a20`. |
| `0x32cb50`, `0x32ca30` | `nvnQueuePresentTexture`, `nvnQueueFinish`. | The loader stores the named lookup results at `0x328ae4` and `0x328ac8` in slots `0x3487988` and `0x3487980`. |
| `0x32caf8`, `0x32cb84` | `nvnSyncInitialize`. | The loader writes slot `0x3488758` at `0x32bb3c`. |
| `0x32cb0c`, `0x32cb98` | `nvnWindowAcquireTexture`. | The loader writes slot `0x3487a08` at `0x328ca4`. |
| `0x32cb1c`, `0x32cba8` | `nvnQueueWaitSync`. | The loader writes slot `0x3488780` at `0x32bbc8`. |
| `0x32cb28`, `0x32cbb4` | `nvnSyncFinalize`. | The loader writes slot `0x3488760` at `0x32bb58`. |
| `0x361d7c` → `0x8e070` | `release_font_work_memory_region` for this invocation. | `nnMain` loads the function address `0x28328b4` into `x1`. The callee puts it in `x3` and tail-branches after adjusting the font subobject arguments. |
| `0x362888` | Delete the graphics context owner. | The call loads the registered deleter at `0x34cadd8`. Graphics context creation stores `delete_graphics_context_owner` at `0x274ea30` in that slot, including the store at `0x3610a8`. |
