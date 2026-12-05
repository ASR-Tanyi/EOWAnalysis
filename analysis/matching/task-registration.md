# Scheduler task registration and removal

This pass adds **18 native-ABI C reconstructions**, with **six byte-exact matches** using Clang 17.0.6.

The Main state registers its scheduled dependency in group `0x927c` at `0x165c00c`. `nnMain` also calls `unregister_async_request` at `0x361358`. This pass follows those paths through ID lookup, task storage, deferred changes and the lifetime methods for Main's callback. All offsets refer to `main` build `9f221e1afa65ba5443e955158ab97da871e5e41f`. [Main state analysis](../game/post-logo-states.md#main-initialization-and-updates) · [Frame dispatch rebuilds](frame-dispatch.md)

## Scheduler state

Registration first reserves the ID in the scheduler-wide hash table. It rejects a duplicate before cloning the callable. After releasing the ID mutex, it checks the active byte and either inserts the task immediately or appends an insert record to the pending deque. Removal erases the reservation first, then extracts the callback and future or appends a remove record. The immediate removal helper expects an ID already committed to a task group. The original faults when that precondition fails, which the C represents with a trap. [Registration C](../../matching/game/scheduler/task_registry.c)

| Scheduler offset | State used by registration and removal |
| ---: | --- |
| `+0x08` | Root of the red-black tree keyed by signed group number |
| `+0x18` | Task group mutex |
| `+0x20` | Hash table of reserved task IDs |
| `+0x48` | Reserved ID mutex |
| `+0x50` | Deque of pending changes |
| `+0x80` | Pending change mutex |
| `+0x88` | Active frame flag read with acquire ordering |

Each group has a separate task hash table. A bucket stores the address of the link immediately before its first node in the list. Rehashing adjusts those links and puts nodes with the same bucket together while preserving their addresses. Removal updates the affected bucket links, transfers the callable and future and unlinks the group if the last task was removed. [Hash table C](../../matching/game/scheduler/task_hash.c) · [Group tree C](../../matching/game/scheduler/task_tree.c)

The pending-change and callable deques both use `0xff0`-byte blocks. The former holds 51 `0x50`-byte records per block and the latter holds 85 `0x30`-byte records. Their growth helpers reuse a front block when the first live entry has advanced past it. Otherwise they add a block and make room in the pointer map. The C copies the map directly when growing a full allocation, which accounts for much of the difference from the original split-buffer code. [Deque C](../../matching/game/scheduler/deque.c)

## Rebuild results

| Function | Offset | Original → rebuilt bytes | Differing bytes |
| --- | ---: | ---: | ---: |
| `register_frame_task` | `0x345a6c` | 372 → 328 | 309 |
| `register_scheduled_task_by_id` | `0x355160` | 956 → 960 | 689 |
| `insert_registered_task_id` | `0x355520` | 776 → 772 | 661 |
| `rehash_integer_id_table` | `0x356640` | 516 → 536 | 166 |
| `insert_scheduler_task_by_id` | `0x355830` | 1656 → 1500 | 1420 |
| `rebalance_red_black_tree_after_insert` | `0x355eb0` | 432 → 404 | 327 |
| `unregister_async_request` | `0xc3bda0` | 688 → 636 | 478 |
| `erase_async_request_record_by_id` | `0xc3c050` | 508 → 524 | 291 |
| `remove_scheduled_task_by_id` | `0x359970` | 1104 → 1128 | 770 |
| `destroy_scheduler_group_tree` | `0x3320e0` | 168 → 168 | 24 |
| `grow_scheduler_change_deque` | `0x356060` | 1496 → 620 | 1454 |
| `grow_callable_deque` | `0x3578d0` | 1496 → 620 | 1454 |

Each lifetime method in Main's scheduled dependency table at `0x312abb8` matches byte for byte. The clone methods copy the service pointer at `+0x08`. [Main callback C](../../matching/game/state/main_task.c)

| Vtable slot | Offset | Bytes |
| --- | ---: | ---: |
| `+0x00` · Destructor | `0xc39d54` | 4 |
| `+0x08` · Deleting destructor | `0xc39d58` | 4 |
| `+0x10` · Heap clone | `0xc39d5c` | 52 |
| `+0x18` · Inline clone | `0xc39d90` | 24 |
| `+0x20` · Inline destruction | `0xc39da8` | 4 |
| `+0x28` · Heap destruction | `0xc39dac` | 4 |

Slot `+0x30` runs the dependency update and writes an empty future. [Scheduled dependency analysis](main-dependency.md)

## Verify

The byte comparison uses Clang and LLD 17.0.6 with the function placed at its original address. Differences include any unmatched tail. The original and rebuilt routines matched in 56 AArch64 emulation cases covering duplicate IDs, signed keys, bucket collisions, rehashing, tree rotations, immediate and deferred removal, block recycling and callback lifetime. A separate sweep matched 498 deque map layouts. The checks compared the live data structures, return values and callback order with runtime calls stubbed.

```sh
python -m pip install -r requirements-rebuild.txt
python -m pip install --target build/zig-0.12.1 'ziglang==0.12.1'
python tools/eow.py index
python tools/match_game.py main:register_scheduled_task_by_id main:insert_scheduler_task_by_id main:unregister_async_request
```

The runner writes the selected compiler profile, original and rebuilt bytes, disassembly and relocation details under `build/game-matching`. [Build layout](../../matching/game/layout.json)
