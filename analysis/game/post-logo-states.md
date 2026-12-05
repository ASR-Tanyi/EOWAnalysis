# Title and Main game states

The last job in the initial Root boot chain, `continue_root_boot_jobs` at `0x16a08f0`, can create a `Title` or `Main` state. The state-name methods return those strings from the primary tables installed by the factories. Addresses are offsets in the `main` NSO for build `9f221e1afa65ba5443e955158ab97da871e5e41f`. [Root boot jobs](root-state.md) · [Main entry](../nnMain.md)

## Root state selection

When Root field `+0xd0` is zero and `+0xd4` is nonzero, the continuation calls `prepare_root_lighting_and_select_state` at `0x16a092c`. That routine calls `apply_single_cubemap_lighting` at `0x16a1788`, then switches on `+0xd4`. Value 1 calls the Title factory, value 2 calls the Main factory, and other values invoke the Root finalizer through slot `+0x50`.

```mermaid
flowchart TD
    Boot["Continue Root boot jobs"] -->|Nonzero mode| Select["Apply lighting and select state"]
    Boot -->|Service flags select Title| Title["Create Title"]
    Boot -->|Follow-on jobs| Entry["Request Main entry dependency"]
    Entry --> Main["Prepare and create Main"]
    Select -->|Mode 1| Title
    Select -->|Mode 2| Main
    Select -->|Other modes| Finish["Finalize Root"]
```

For mode zero, the continuation checks the object at `0x34bc848` under its write lock. It can call `create_title_game_state` directly at `0x16a0aac`. The other path appends the two jobs below and schedules the chain at `0x16a1168`.

| Append site | Callable table | Slot `+0x30` |
| --- | --- | --- |
| `0x16a0ff4` | `0x3269ed8` | `0x16a2f90` · `request_main_entry_dependency`. Checks the captured result and returns the dependency from the selected service record. |
| `0x16a102c` | `0x3269e90` | `0x16a2130` · `prepare_and_create_main_game_state`. Processes the service record and calls the Main factory at `0x16a2234` while holding the write lock. |

Both factories retain Root through `lock_weak_root_game_state` and pass the new state to the frame registry at `0x34bd4e8`. They publish the new state and its control block at Root `+0x80/+0x88`. Each sets up a completion callable that clears the child pair and calls `prepare_root_lighting_and_select_state` again. [Frame registry dispatch](frame-scheduler.md#registered-game-state-updates)

| Factory evidence | Title | Main |
| --- | --- | --- |
| Factory | `0x16a1820` · `create_title_game_state` | `0x16a22a0` · `create_main_game_state` |
| Primary vptr store | `0x16a1940` → `0x3269f40` | `0x16a23c4` → `0x3268098` |
| Initializer call | `0x16a1a4c` | `0x16a27ac` |
| Registry insertion | `0x16a1aa4` | `0x16a2804` |
| Root child pair store | `0x16a1aec` | `0x16a284c` |
| Completion callable | `0x3269d90` → `0x16a32b0` · `resume_root_after_title_state` | `0x3269e10` → `0x16a2c80` · `resume_root_after_main_state` |

## Primary lifecycle slots

| Slot | Title | Main |
| --- | --- | --- |
| `+0x00` | `0x16b88bc` · `destroy_title_game_state` | `0x165acf0` · `destroy_main_game_state` |
| `+0x08` | `0x16b88c0` · `delete_title_game_state` | `0x165acf4` · `delete_main_game_state` |
| `+0x10` | `0x165ad18` · returns the subobject at `+0x30` | `0x165ad18` |
| `+0x18` | `0x165ad20` · `get_game_state_status_byte` | `0x165ad20` |
| `+0x20` | `0x16b88e4` · `update_title_game_state` | `0x165ad30` · `update_main_game_state` |
| `+0x28` | `0x16b88f0` · `matches_title_game_state_type` | `0x165b4a8` · `matches_main_game_state_type` |
| `+0x30` | `0x16b89c8` · `get_title_game_state_type` | `0x165b580` · `get_main_game_state_type` |
| `+0x38` | `0x165b5d8` · returns registry tag 0 | `0x165b5d8` |
| `+0x40` | `0x16b8a20` · `get_title_game_state_name` | `0x165b5e0` · `get_main_game_state_name` |
| `+0x48` | `0x16b8a40` · `initialize_title_game_state` | `0x165b600` · `initialize_main_game_state` |
| `+0x50` | `0x16b9420` · `finalize_title_game_state` | `0x165e5b0` · `finalize_main_game_state` |

The Main type token is at `0x34a9138`. The Root lighting update and frame task 8 both call `retain_active_scene_component`, which uses that token to check the Root child before returning the child's component at `+0x90`. [Active-scene lookup assembly](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/360870/asm)

## Title initialization and updates

The Title factory installs the substate controller table `0x326a048` at Title `+0x70`. The initializer calls `append_title_substate` at `0x16b8b98` and `0x16b8c7c`, adding two 0xa0-byte records. The second is named `Finish`. The initializer also constructs `ui/Title.arc` at `0x16b8da0`. [Title initializer assembly](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/16b8a40/asm)

| Path | Relocated target | Role |
| --- | --- | --- |
| Title archive completion, table `0x3429ae8` | `0x2686b30` · `initialize_title_ui_fonts` | Reads `Main.bffnt` and loads the other Title font families from the archive. |
| Title boot chain, table `0x326a140` | `0x16b9da0` · `finish_title_boot_and_restore_cpu_mode` | Looks up UI resource ID `0x4f`, restores CPU mode when boosted and clears the boot byte at `0x34bd850`. |
| Title update, controller slot `+0x28` | `0x16b8778` · `update_title_substate` | Applies a pending substate change, ticks the active record and adds the frame delta to the elapsed time. |
| Finish tick, table `0x326a090` | `0x16ba0c0` · `run_title_finish_substate` | Releases the tracked resources and sets the state byte at `+0x68`. The controller invokes the current tick callable at `0x16b8810`. |

The Title finalizer queues IDs `0x4f` and `0x50` and switches the controller to index 1. It calls the outgoing substate's exit handler at `0x16b9458` and the incoming substate's entry handler at `0x16b9474`. The per-frame dispatcher checks the status byte before and after a state's update.

## Main initialization and updates

`initialize_main_game_state` loads `kodama/PlayRegionCamera.kobin` at `0x165b6d4` and looks up `MainCamera` at `0x165b75c`. It loads the common event bundle and builds a batch dependency at `0x165d7bc`. It also registers a task with group `0x927c` and a dynamically assigned ID in the nested frame scheduler at `0x165c00c`. Its callable table `0x312abb8` resolves to `update_main_scheduled_dependency` at slot `+0x30`. The task uses the captured service's `+0x20` object when available. [Main initializer assembly](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/165b600/asm)

The callback's inline and heap clone methods copy the borrowed service pointer at `+0x08`. All six lifetime methods in its table rebuild byte for byte with Clang 17.0.6. [Task registration rebuilds](../matching/task-registration.md)

The Main initializer adds six jobs and schedules them through `schedule_boot_job_chain` at `0x165e084`.

| Append site | Callable table | Slot `+0x30` |
| --- | --- | --- |
| `0x165dd88` | `0x3268470` | `0x1669790` · `load_main_effect_and_ui_resources`. Loads the particle bundles, `ui/GameMain.arc` and related UI data. |
| `0x165ddb0` | `0x3268428` | `0x1669710` · `retain_main_boot_dependency`. Returns the retained and adjusted captured dependency. |
| `0x165ddf0` | `0x32683e0` | `0x1668d10` · `load_main_font_projects`. Registers a resource provider and loads `nectar/main.bfntpj` and `nectar/villa.bfntpj`. |
| `0x165de14` | `0x3268398` | `0x1668950` · `retain_main_resource_dependency`. Returns its captured resource dependency to the chain. |
| `0x165de48` | `0x3268350` | `0x16685b0` · `publish_main_boot_resource`. Waits for a typed resource result and publishes it at `0x34a8f68`. |
| `0x165de6c` | `0x3268188` | `0x165ff80` · `initialize_main_effect_and_region_data`. Resolves particle resources and loads `CrackRegion.gsheet` and `EnvironmentalEffect.kobin`. |

## Per-frame Main update

Once registered, the Main state can receive the common update call at `0x274adcc`. Its update reads the frame delta at `0x34d1960` and passes the boolean derived from state byte `+0x28b` to the scene updater. The update has separate paths for scene transitions, weather preset changes and environment time overrides. [Main update assembly](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/165ad30/asm)

| Call site | Callee | Observed behavior |
| --- | --- | --- |
| `0x165b030` | `0x166f500` · `update_main_scene_and_transitions` | Checks the active scene, handles state changes and can request the respawn event. |
| `0x165b0ec` | `0x17a5c50` · `select_scene_weather_preset` | When the queued preset timer expires, finds the named preset and resolves its weather parameters. Two lookup paths use the maps at entry `+0x30` and `+0x40`. |
| `0x165b138`, `0x165b280` | `0x17a2780` · `select_next_weather_condition` | Checks condition flags and elapsed time. The timer-driven path can select a new index from weighted weather choices. |
| `0x165b3a0` | `0x1671bec` · `apply_main_environment_time_override` | Applies the requested time and calculated time step through `set_scene_environment_time`. |

On the respawn path, the scene updater loads `event/Respawn.bfevfl` at `0x16713f0` and uses `wait_for_event_flow_resource` at `0x16713fc`. It passes the entry name `PassOut` to `create_named_event_flow_instance` at `0x1671420` and calls `bind_event_flow_services` at `0x1671434` when an instance exists. The binder resolves named services such as `EventFlags`, `Camera` and `Environment`. [Scene updater assembly](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/166f500/asm)

The scheduled dependency callback selects a compatible alternate for the primary object, updates its blend and weight state, and returns an empty future. The concrete class names and the other scene transition cases remain open. [Scheduled dependency analysis](../matching/main-dependency.md)

```sh
python tools/eow.py graph main:update_main_game_state --depth 2 --out build/main-state-update.tsv
python tools/eow.py function main:update_main_scene_and_transitions --format dot --out build/main-scene-transitions.dot
```
