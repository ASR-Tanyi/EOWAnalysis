# Root game state

`nnMain` calls `initialize_game_subsystems` at `0x361024`. The factory installs the Root table at `0x34506c`, invokes its initialization slot at `0x3451fc` and publishes the state at `0x34bd718`. Offsets below are relative to the `main` NSO in build `9f221e1afa65ba5443e955158ab97da871e5e41f`. [Main entry](../nnMain.md)

## Lifecycle table

The table address point is `0x3269630`. Its 11 entries are RELR-backed pointers. The factory's receiver is the allocation at `0x345000`, whose primary vptr it writes at `0x34506c`.

| Offset | Target | Evidence |
| --- | --- | --- |
| `+0x00` | `0x169c42c` · `destroy_root_game_state` | Branches to `release_root_game_state_members` at `0x16b7c10`. |
| `+0x08` | `0x169c430` · `delete_root_game_state` | Calls the member destructor and passes the receiver to `operator delete`. |
| `+0x10` | `0x165ad18` · `adjust_pointer_30_165ad18` | Returns the receiver's `+0x30` subobject. |
| `+0x18` | `0x165ad20` · `get_game_state_status_byte` | Returns the byte at `+0x68`, the field `nnMain` checks at `0x361158`. |
| `+0x20` | `0x169c460` · `update_root_cubemap_lighting` | Advances lighting blends using the frame delta and writes the selected cubemaps' coefficients. |
| `+0x28` | `0x169d11c` · `matches_root_game_state_type` | Compares the supplied token against `0x34a9128` and `0x34cac78`. |
| `+0x30` | `0x169d1f4` · `get_root_game_state_type` | Lazily initializes and returns the token at `0x34a9128`. |
| `+0x38` | `0x165b5d8` · `return_0_165b5d8` | Returns the integer tag passed to the factory registry at `0x34525c`. |
| `+0x40` | `0x169d24c` · `get_root_game_state_name` | Writes the pointer and length of `Root` through `x8`. |
| `+0x48` | `0x169d260` · `initialize_root_game_state` | Loads boot resources and schedules the dependent initialization jobs. |
| `+0x50` | `0x169f410` · `finalize_root_game_state` | Shuts down services and releases resources, including the maps shared with initialization. |

The factory call at `0x3451fc` loads slot `+0x48` from the new state. Frame task 1 walks the factory's registry and invokes slot `+0x20` at `0x274adcc` when the state passes its status check. For Root, the relocated slot at `0x3269650` supplies the lighting update. [Registry dispatch](frame-scheduler.md#registered-game-state-updates) · [Cubemap lighting update](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/169c460/asm)

## Boot initialization

`initialize_root_game_state` starts with time-sensitive setup, including a conditional CPU boost request. It prepares actor profiles, shared textures, `FadePreset.gsheet`, `UiOperation.gsheet`, the boot UI archive and font assets. The following are all 15 distinct local direct callees in their first-call order.

| First site | Callee | Role in the initializer |
| --- | --- | --- |
| `0x169d2d4` | `0x3884d0` · `clear_boot_resource_maps` | Clears the old maps at `0x3496f60` and `0x3496f88` under their write locks. The finalizer also calls it at `0x169f450`. |
| `0x169d3b4` | `0x2736940` · `load_resource_by_path` | Receives a result pointer in `x0`, the loader in `x1` and a path view in `x2`. The first path is `actor/ActorProfile.apd`. |
| `0x169d554` | `0x38a680` · `wait_for_resource_completion` | Waits for the shared-texture metadata result and services thread-local callbacks while it is pending. |
| `0x169d994` | `0xd9c600` · `insert_resource_bundle_entry` | Inserts a name and retained resource references into the bundle map. |
| `0x169d9e8` | `0xd9ccf0` · `load_resource_into_bundle` | Loads the supplied path and puts its handle in the bundle. The first supplied path is `datasheets/ui/UiOperation.gsheet`. |
| `0x169da8c` | `0xd9c160` · `create_resource_batch_completion` | Attaches callbacks to the selected list of resource handles and tracks completion across the batch. |
| `0x169dc00` | `0x15a51d0` · `construct_named_resource_bundle` | Initializes the bundle for `ui/Boot.arc` and retains its completion handle. |
| `0x169ebbc` | `0xcd2bc0` · `create_boot_archive_completion` | Builds the dependency used when scheduling the font callback. |
| `0x169ecf0` | `0x5035b0` · `enqueue_thread_local_job` | Posts the font callback to the current thread's queue when it cannot attach it to a pending resource. |
| `0x169ed9c` | `0x166eba0` · `create_boot_data_completion` | Combines the boot data dependencies before the remaining initialization jobs. |
| `0x169ef30` | `0x164bcc0` · `append_boot_job` | Copies one callable into the boot chain's deque. The initializer appends four jobs. |
| `0x169f138` | `0x164c3c0` · `schedule_boot_job_chain` | Retains the chain, attaches its continuation to the dependency or queues the continuation locally. |
| `0x169f338` | `0x33a1f0` · `construct_runtime_service_context` | Constructs the service context on the guarded path. |
| `0x169f350` | `0x1d0` · `register_module_atexit` | Registers destructors for the guarded service context and font registry. |
| `0x169f380` | `0x267aa60` · `construct_font_resource_registry` | Initializes the registry used by the font completion callback. |

At `0x169ec80` the initializer constructs the font callback with table `0x3429a20`. Its slot `+0x30` points to `initialize_boot_ui_fonts` at `0x2684e50`. That routine looks up `ui/Boot.arc`, takes `Main.bffnt` from the archive and installs the remaining boot fonts.

The boot chain's continuation uses table `0x342b078`, whose slot `+0x30` points to `resume_boot_job_chain`. The runner invokes each queued callable through slot `+0x30` at `0x164c990` and attaches a continuation when the job returns a pending dependency.

| Append site | Callable table | Relocated invocation target |
| --- | --- | --- |
| `0x169ef30` | `0x32698b0` | `0x16ace40` · `initialize_root_game_data`. Loads item and UI resources, initializes locale messages and enumerates the cubemap directory. |
| `0x169ef50` | `0x32697b0` | `0x16a35a0` · `prepare_boot_dungeon_data`. Calls the `MajorDungeonDefinition.gsheet` loader at `0x16a35cc` and initializes game data services. |
| `0x169ef70` | `0x3269768` | `0x16a33cc` · `finish_startup_logo_and_restore_cpu_mode`. Calls `nn::oe::FinishStartupLogo` at `0x16a346c` and conditionally resets CPU boost. |
| `0x169ef90` | `0x3269720` | `0x16a08f0` · `continue_root_boot_jobs`. Checks the Root boot state and can schedule a follow-on chain. |

The last job selects the next state or schedules a dependency before creating it. [Title and Main state selection](post-logo-states.md#root-state-selection)

## Resource worker path

```mermaid
flowchart TD
    Resolve["Resolve resource request"] -->|Available| Result["Return resource handle"]
    Resolve -->|Pending load| Queue["Queue load job"]
    Queue --> Result
    Queue --> Worker["Load through resource provider"]
    Worker --> Signal["Fulfill job promise"]
```

`load_resource_by_path` calls `resolve_resource_load_request` at `0x27369b8`. The resolver finds or creates a request record under the resource mutex, checks the retained results and prepares a load handle. On the queued path it uses the manager's mutex at `+0x50` and condition variable at `+0x58`. [Resource loader](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/2736940/asm)

| Site or slot | Target | How it is selected |
| --- | --- | --- |
| `0x33ae38`, `0x33ae90` | `construct_worker_thread_group` | The manager builds two groups with one thread each. The captured factories at `0x2734860` and `0x27348d0` supply priorities `0x13` and `0x12`. |
| `0x3448398` | `run_worker_group_queue` | Slot `+0x30` of the group callable installed at `0x357694`. The worker waits for a job or the group's stop byte. |
| `0x34344c0` | `run_resource_job_and_signal_completion` | Slot `+0x30` of the queued callable table installed at `0x2736bcc`. |
| `0x3434478` | `run_captured_resource_load` | Slot `+0x28` of the payload table installed at `0x2736a78`. The job invokes it at `0x2737f64`. |
| `0x2738344` | `execute_resource_load_request` | The payload calls the executor with the retained request and dependency. It resolves a provider with the request's 16-byte key at `0x2738808`. |
| `0x2737f6c` | `std::__1::promise<void>::set_value` | The job fulfills its promise after invoking the payload. |

## Cubemap lighting update

The Root method at `0x169c460` retains a component of the active scene, reads the frame delta at `0x34d1960` and changes blend weights. Its update path can load a named map from `cubemap/global/{}.bntx`, sort blend records and copy `shcoef_r`, `shcoef_g` and `shcoef_b` into the lighting context at `0x34bd780`.

| First site | Callee | Role in the update |
| --- | --- | --- |
| `0x169c49c` | `0x360870` · `retain_active_scene_component` | Checks the active state's child class and retains its component. |
| `0x169c4c8` | `0x5b9a50` · `is_active_scene_flag_11c_set` | Tests the scene flag used by the blend update. |
| `0x169c788` | `0x235df70` · `load_cubemap_blend_resource` | Formats the map path, looks up the resource and prepares its blend record. |
| `0x169c914` | `0x274d230` · `release_intrusive_resource_reference` | Decrements a resource reference and performs retirement or cleanup. |
| `0x169ca2c` | `0x235f330` · `sort_cubemap_blend_records` | Orders the 0x30-byte records by their weight at `+0x28`. |
| `0x169ca70` | `0x275d700` · `resize_cubemap_blend_slots` | Sizes the lighting records and resource pointers to the blend count. |
| `0x169cd3c` | `0x275d5bc` · `write_cubemap_sh_coefficients` | Writes nine coefficients per color channel for the indexed lighting slot. |
| `0x169ceb4` | `0x235ef90` · `apply_single_cubemap_lighting` | Configures one cubemap and publishes its coefficients. |
| `0x169d004`, `0x169d008` | `0x235ff08`, `0xb8bf58` | Report vector index errors. |
| `0x169d028`, `0x169d040` | `0x33a1f0`, `0x1d0` | Construct the guarded runtime service context and register its destructor. |
| `0x169d054`, `0x169d0a0` | `0x235ef7c`, `0x3358d0` | Report vector length or array allocation errors. |

The Root initializer and cubemap update can be explored from their recovered entries with the same graph and CFG exporter used for `nnMain`.

```sh
python tools/eow.py graph main:initialize_root_game_state --depth 2 --out build/root-state.tsv
python tools/eow.py function main:update_root_cubemap_lighting --format dot --out build/root-cubemap.dot
```
