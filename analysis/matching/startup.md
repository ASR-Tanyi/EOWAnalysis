# Startup rebuild results

This native C pass starts at `rtld+0x0` and follows the named startup call graph in breadth-first order. It rebuilt **58 functions**, of which **25 match the original instruction bytes** at their linked analysis addresses.

The linked `rtld_entry` is 204 bytes against 196 original bytes, with 145 differing bytes. Its compiler-generated boot body is 132 bytes against 124 original bytes. The other 72 bytes come from the NSO header and the register-preserving exception adapter. The original boot body has no stack frame. Clang emits a frame while preserving the arguments observed at each handoff.

The walk resolves 55 assembly bridges and records 1,664 pending entries, including 1,622 constructor targets from `DT_INIT_ARRAY`. Pending startup callees include `sdk+0x14a5b8` (`UserExceptionHandler`), `sdk+0x98e20` (`__nnmusl_init_dso`) and `main+0x360b70` (`nnMain`).

Compiler `clang version 22.1.8`, target `aarch64-linux-musl`, CPU `cortex_a57`. The byte score counts unequal bytes at the same offset and any extra or missing tail bytes. Each function directory contains the compiler profiles in `report.json` and the instruction comparison in `diff.txt`.

| Function | Address | Source | Original bytes | Rebuilt bytes | Differing bytes |
| --- | --- | --- | ---: | ---: | ---: |
| `rtld_entry` | [rtld+0x0](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/0/rebuild) | [rtld_entry.c](../../matching/rtld_entry.c) | 196 | 204 | 145 |
| `fill_bytes` | [rtld+0x2010](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/2010/rebuild) | [rtld_memory.c](../../matching/rtld_memory.c) | 204 | 196 | 104 |
| `apply_loader_self_relocations` | [rtld+0x1a40](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1a40/rebuild) | [rtld_relocations.c](../../matching/rtld_relocations.c) | 492 | 476 | 433 |
| `initialize_module_loader` | [rtld+0x100](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/100/rebuild) | [rtld_modules.c](../../matching/rtld_modules.c) | 3800 | 3336 | 3473 |
| `get_early_sdk_callback` | [rtld+0x1730](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1730/rebuild) | [rtld_callbacks.c](../../matching/rtld_callbacks.c) | 12 | 12 | **0** |
| `get_module_init_callback` | [rtld+0x1740](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1740/rebuild) | [rtld_callbacks.c](../../matching/rtld_callbacks.c) | 12 | 12 | **0** |
| `get_module_fini_callback` | [rtld+0x1750](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1750/rebuild) | [rtld_callbacks.c](../../matching/rtld_callbacks.c) | 12 | 12 | **0** |
| `svc_return_from_exception` | [rtld+0x1ff0](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1ff0/rebuild) | [rtld_syscalls.c](../../matching/rtld_syscalls.c) | 8 | 8 | **0** |
| `svc_break` | [rtld+0x1fe0](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1fe0/rebuild) | [rtld_syscalls.c](../../matching/rtld_syscalls.c) | 8 | 8 | **0** |
| `apply_module_relative_relocations` | [rtld+0x11f0](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/11f0/rebuild) | [rtld_relocations.c](../../matching/rtld_relocations.c) | 444 | 400 | 268 |
| `svc_query_memory` | [rtld+0x1fc8](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1fc8/rebuild) | [rtld_syscalls.c](../../matching/rtld_syscalls.c) | 24 | 28 | 26 |
| `find_module_header` | [rtld+0xfe0](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/fe0/rebuild) | [rtld_modules.c](../../matching/rtld_modules.c) | 516 | 420 | 447 |
| `lookup_module_symbol` | [rtld+0x13f0](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/13f0/rebuild) | [rtld_symbols.c](../../matching/rtld_symbols.c) | 488 | 464 | 411 |
| `lookup_global_symbol` | [rtld+0x15e0](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/15e0/rebuild) | [rtld_symbols.c](../../matching/rtld_symbols.c) | 136 | 136 | **0** |
| `c_string_length` | [rtld+0x20e0](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/20e0/rebuild) | [rtld_memory.c](../../matching/rtld_memory.c) | 256 | 260 | 86 |
| `svc_output_debug_string` | [rtld+0x1fe8](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1fe8/rebuild) | [rtld_syscalls.c](../../matching/rtld_syscalls.c) | 8 | 8 | **0** |
| `nn::init::Start` | [sdk+0x110dd0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/110dd0/rebuild) | [sdk_start.c](../../matching/sdk_start.c) | 96 | 96 | **0** |
| `report_loader_failure` | [rtld+0x13b0](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/13b0/rebuild) | [rtld_syscalls.c](../../matching/rtld_syscalls.c) | 56 | 56 | **0** |
| `module_rodata_has_offset_word` | [rtld+0x1930](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1930/rebuild) | [rtld_modules.c](../../matching/rtld_modules.c) | 116 | 48 | 105 |
| `branch_to_move_bytes` | [rtld+0x2000](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/2000/rebuild) | [rtld_memory.c](../../matching/rtld_memory.c) | 4 | 4 | **0** |
| `compare_c_strings` | [rtld+0x2440](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/2440/rebuild) | [rtld_memory.c](../../matching/rtld_memory.c) | 204 | 220 | 187 |
| `resolve_plt_jump_slot` | [rtld+0x1760](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1760/rebuild) | [rtld_modules.c](../../matching/rtld_modules.c) | 456 | 444 | 379 |
| `thunk_to_init_libc0_110e30` | [sdk+0x110e30](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/110e30/rebuild) | [sdk_start.c](../../matching/sdk_start.c) | 4 | 4 | **0** |
| `set_loader_ready_flag` | [rtld+0x1a18](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1a18/rebuild) | [rtld_callbacks.c](../../matching/rtld_callbacks.c) | 28 | 16 | 28 |
| `thunk_to_init_libc1_110e40` | [sdk+0x110e40](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/110e40/rebuild) | [sdk_start.c](../../matching/sdk_start.c) | 4 | 4 | **0** |
| `thunk_to_init_libc2_110e50` | [sdk+0x110e50](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/110e50/rebuild) | [sdk_start.c](../../matching/sdk_start.c) | 4 | 4 | **0** |
| `run_module_init_callbacks` | [rtld+0x1670](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1670/rebuild) | [rtld_callbacks.c](../../matching/rtld_callbacks.c) | 104 | 104 | **0** |
| `run_module_fini_callbacks` | [rtld+0x16e0](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/16e0/rebuild) | [rtld_callbacks.c](../../matching/rtld_callbacks.c) | 72 | 72 | **0** |
| `move_bytes` | [rtld+0x2200](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/2200/rebuild) | [rtld_memory.c](../../matching/rtld_memory.c) | 556 | 384 | 537 |
| `nnosInitialize` | [sdk+0x149320](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/149320/rebuild) | [sdk_os_startup.c](../../matching/sdk_os_startup.c) | 616 | 564 | 437 |
| `nninitInitializeSdkModule` | [sdk+0x110d60](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/110d60/rebuild) | [sdk_start.c](../../matching/sdk_start.c) | 68 | 68 | **0** |
| `nninitStartup` | [main+0x360ab0](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/360ab0/rebuild) | [main_startup.c](../../matching/main_startup.c) | 148 | 148 | 20 |
| `_init` | [sdk+0x400](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/400/rebuild) | [module_startup.c](../../matching/module_startup.c) | 352 | 228 | 332 |
| `_init` | [subsdk1+0x20](https://asr-tanyi.github.io/EOWAnalysis/#fn/subsdk1/20/rebuild) | [module_startup.c](../../matching/module_startup.c) | 352 | 228 | 330 |
| `_init` | [subsdk0+0x10](https://asr-tanyi.github.io/EOWAnalysis/#fn/subsdk0/10/rebuild) | [module_startup.c](../../matching/module_startup.c) | 352 | 228 | 328 |
| `_init` | [main+0x10](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/10/rebuild) | [module_startup.c](../../matching/module_startup.c) | 352 | 228 | 333 |
| `module_fini` | [rtld+0x1ea0](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1ea0/rebuild) | [module_startup.c](../../matching/module_startup.c) | 96 | 92 | 61 |
| `_fini` | [main+0x170](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/170/rebuild) | [module_startup.c](../../matching/module_startup.c) | 96 | 92 | 61 |
| `_fini` | [subsdk0+0x170](https://asr-tanyi.github.io/EOWAnalysis/#fn/subsdk0/170/rebuild) | [module_startup.c](../../matching/module_startup.c) | 96 | 92 | 61 |
| `_fini` | [subsdk1+0x180](https://asr-tanyi.github.io/EOWAnalysis/#fn/subsdk1/180/rebuild) | [module_startup.c](../../matching/module_startup.c) | 96 | 92 | 60 |
| `_fini` | [sdk+0x560](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/560/rebuild) | [module_startup.c](../../matching/module_startup.c) | 96 | 92 | 61 |
| `nninitFinalizeSdkModule` | [sdk+0x110db0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/110db0/rebuild) | [sdk_start.c](../../matching/sdk_start.c) | 4 | 4 | **0** |
| `nnosQuickExit` | [sdk+0x140f80](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/140f80/rebuild) | [sdk_start.c](../../matching/sdk_start.c) | 12 | 12 | **0** |
| `_init_libc0` | [sdk+0x56b120](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/56b120/rebuild) | [sdk_start.c](../../matching/sdk_start.c) | 4 | 4 | **0** |
| `svc_query_memory` | [sdk+0x1754dc](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1754dc/rebuild) | [rtld_syscalls.c](../../matching/rtld_syscalls.c) | 24 | 28 | 26 |
| `_init_libc1` | [sdk+0x56b130](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/56b130/rebuild) | [sdk_start.c](../../matching/sdk_start.c) | 24 | 24 | **0** |
| `uses_nn_os_GetThreadAvailableCoreMask_14b5f0` | [sdk+0x14b5f0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/14b5f0/rebuild) | [sdk_start.c](../../matching/sdk_start.c) | 20 | 20 | **0** |
| `allocate_thread_local_memory` | [main+0x360b44](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/360b44/rebuild) | [main_startup.c](../../matching/main_startup.c) | 20 | 20 | **0** |
| `free_thread_local_memory` | [main+0x360b58](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/360b58/rebuild) | [main_startup.c](../../matching/main_startup.c) | 24 | 24 | **0** |
| `_init_libc2` | [sdk+0x56b150](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/56b150/rebuild) | [sdk_start.c](../../matching/sdk_start.c) | 4 | 4 | **0** |
| `finalize_module_atexit` | [rtld+0x1f00](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1f00/rebuild) | [module_startup.c](../../matching/module_startup.c) | 184 | 184 | 49 |
| `finalize_module_atexit` | [main+0x260](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/260/rebuild) | [module_startup.c](../../matching/module_startup.c) | 184 | 184 | 47 |
| `finalize_module_atexit` | [subsdk0+0x260](https://asr-tanyi.github.io/EOWAnalysis/#fn/subsdk0/260/rebuild) | [module_startup.c](../../matching/module_startup.c) | 184 | 184 | 49 |
| `finalize_module_atexit` | [subsdk1+0x270](https://asr-tanyi.github.io/EOWAnalysis/#fn/subsdk1/270/rebuild) | [module_startup.c](../../matching/module_startup.c) | 184 | 184 | 49 |
| `finalize_module_atexit` | [sdk+0x650](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/650/rebuild) | [module_startup.c](../../matching/module_startup.c) | 184 | 184 | 49 |
| `nn::os::QueryMemoryInfo` | [sdk+0x143650](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/143650/rebuild) | [sdk_os_startup.c](../../matching/sdk_os_startup.c) | 4 | 4 | **0** |
| `nn::os::detail::DebugImplByHorizon::QueryMemoryInfo` | [sdk+0x14705c](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/14705c/rebuild) | [sdk_os_startup.c](../../matching/sdk_os_startup.c) | 192 | 192 | 89 |
| `svc_get_info` | [sdk+0x17566c](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/17566c/rebuild) | [rtld_syscalls.c](../../matching/rtld_syscalls.c) | 24 | 32 | 29 |

Run `python tools/match_startup.py` after [indexing the ExeFS](../../README.md#reproduce-the-analysis) to save the call walk, individual instruction diffs and linked candidates. [Linker bindings](../../matching/startup.json) · [Entry adapter](../../matching/rtld_entry.S)
