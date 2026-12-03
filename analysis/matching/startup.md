# Startup rebuild results

The native C pass starts at `rtld+0x0` and follows callees in breadth-first order. It covers **240 functions**, with **112 byte-for-byte AArch64 matches** at their linked analysis addresses.

The central heap pass adds 42 functions, including 17 exact matches. `TlsHeapCentral::Init` sets up page-span pointers and tags, creates a descriptor page and registers the heap header, descriptor page and free span. It places span pointers at the first and last page of each range. The virtual path also builds a backing-page bitmap and destroys the mutex if the backing request fails. [Span initialization](../../matching/startup/sdk/tls_heap.c) · [Recovered layout](../../matching/startup/sdk/tls_heap.h)

`CentralHeap::Alloc` dispatches to a small size class, ordinary pages or a higher-alignment page allocator. The nlib adapters round virtual reservations to pages, fall back to 2 MiB process-heap blocks, and record translated errors through TLS. The VAMM manager searches address gaps with guard pages, checks that page mappings fit their reservation, and unmaps a range before removing its record. Differential tests check the page metadata, backing failure, size-class dispatch and reservation bounds against the original instructions under mocked services. [Central allocator](../../matching/startup/sdk/allocator.c) · [nlib memory adapters](../../matching/startup/sdk/nlib_memory.c) · [VAMM](../../matching/startup/sdk/vamm.c)

The memory and RNG pass added 34 functions, including 9 exact matches. The process heap searches for the smallest fitting free span, splits it for allocation, and coalesces adjacent spans when the heap grows. On shrink it checks the free span at the heap end before requesting a smaller mapping. `CentralHeap::Init` aligns caller-owned memory or reserves virtual backing, retrying with an extra page if the first address is misaligned. [Process heap](../../matching/startup/sdk/heap_manager.c) · [Central heap](../../matching/startup/sdk/allocator.c)

VAMM maps a page for range metadata, stores the alias reservation and end sentinel, and keeps ranges ordered in a red-black tree. Its fixed-size pool and the error-context work buffer use the rebuilt LMEM unit heap. The error-context buffer also creates two expandable heaps and attaches 16 series records. TinyMT mixes the seed words, repairs the zero state and advances the generator eight times. The differential checks compare these memory and RNG paths with the original instructions under mocked services. [VAMM](../../matching/startup/sdk/vamm.c) · [LMEM](../../matching/startup/sdk/lmem.c) · [Error context](../../matching/startup/sdk/error_context.c) · [TinyMT](../../matching/startup/sdk/os_rng.c)

The earlier thread and shutdown pass added 34 functions, including 21 exact matches. The main-thread constructor queries the stack mapping, kernel priority and thread ID, then loads `TPIDR_EL0` from the Horizon TLS record. Application TLS slots are searched from 0 to 15. SDK slots are searched from 31 down to 17. Slot 16 is skipped by both searches. [Thread and TLS source](../../matching/startup/sdk/os_thread.c)

The lock code follows the owner handle and waiter bit through the exclusive operations and kernel arbitration. The writer lock waits on its condition key until active readers drain. Release wakes a waiting writer first, or broadcasts to the readers when there are no waiting writers. Quick exit pops callbacks in reverse registration order, releases the registry lock around each call and returns with the lock held for `_Exit`. [Lock source](../../matching/startup/sdk/os_locks.c) · [Quick-exit source](../../matching/startup/libc/sdk_libc.c) · [Horizon SVC ABI](https://switchbrew.org/wiki/SVC)

The linked `rtld_entry` measures 204 bytes against 196 original bytes, with 145 differing bytes. The compiler-generated boot body measures 132 bytes against 124 original bytes. A 72-byte adapter emits the NSO header and dispatches exceptions. Clang emits a stack frame in the boot body.

The walk has 184 assembly bridges and 1,649 pending entries. It reaches 1,622 constructor targets from `DT_INIT_ARRAY`. The newly reached allocator callees include `AllocPages_` at `sdk+0x130ae0`, `CacheSmallMemory_` at `sdk+0x1333d0`, and `remove_vamm_range` at `sdk+0x146030`. `UserExceptionHandler`, `__nnmusl_init_dso`, and native `nnMain` remain pending. The quick-exit and `pthread_once` callback sites read their targets at runtime.

Compiler `clang version 22.1.8`, target `aarch64-linux-musl`, CPU `cortex_a57`. The score counts differing bytes at the same offset and any extra or missing tail bytes. Each function directory contains the compiler profiles in `report.json` and the instruction comparison in `diff.txt`.

| Function | Address | Source | Original bytes | Rebuilt bytes | Differing bytes |
| --- | --- | --- | ---: | ---: | ---: |
| `rtld_entry` | [rtld+0x0](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/0/rebuild) | [rtld/rtld_entry.c](../../matching/startup/rtld/rtld_entry.c) | 196 | 204 | 145 |
| `fill_bytes` | [rtld+0x2010](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/2010/rebuild) | [libc/memory.c](../../matching/startup/libc/memory.c) | 204 | 196 | 104 |
| `apply_loader_self_relocations` | [rtld+0x1a40](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1a40/rebuild) | [rtld/rtld_relocations.c](../../matching/startup/rtld/rtld_relocations.c) | 492 | 476 | 433 |
| `initialize_module_loader` | [rtld+0x100](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/100/rebuild) | [rtld/rtld_modules.c](../../matching/startup/rtld/rtld_modules.c) | 3800 | 3336 | 3473 |
| `get_early_sdk_callback` | [rtld+0x1730](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1730/rebuild) | [rtld/rtld_callbacks.c](../../matching/startup/rtld/rtld_callbacks.c) | 12 | 12 | **0** |
| `get_module_init_callback` | [rtld+0x1740](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1740/rebuild) | [rtld/rtld_callbacks.c](../../matching/startup/rtld/rtld_callbacks.c) | 12 | 12 | **0** |
| `get_module_fini_callback` | [rtld+0x1750](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1750/rebuild) | [rtld/rtld_callbacks.c](../../matching/startup/rtld/rtld_callbacks.c) | 12 | 12 | **0** |
| `svc_return_from_exception` | [rtld+0x1ff0](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1ff0/rebuild) | [horizon/svc.c](../../matching/startup/horizon/svc.c) | 8 | 8 | **0** |
| `svc_break` | [rtld+0x1fe0](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1fe0/rebuild) | [horizon/svc.c](../../matching/startup/horizon/svc.c) | 8 | 8 | **0** |
| `apply_module_relative_relocations` | [rtld+0x11f0](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/11f0/rebuild) | [rtld/rtld_relocations.c](../../matching/startup/rtld/rtld_relocations.c) | 444 | 400 | 268 |
| `svc_query_memory` | [rtld+0x1fc8](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1fc8/rebuild) | [horizon/svc.c](../../matching/startup/horizon/svc.c) | 24 | 28 | 26 |
| `find_module_header` | [rtld+0xfe0](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/fe0/rebuild) | [rtld/rtld_modules.c](../../matching/startup/rtld/rtld_modules.c) | 516 | 420 | 447 |
| `lookup_module_symbol` | [rtld+0x13f0](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/13f0/rebuild) | [rtld/rtld_symbols.c](../../matching/startup/rtld/rtld_symbols.c) | 488 | 464 | 411 |
| `lookup_global_symbol` | [rtld+0x15e0](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/15e0/rebuild) | [rtld/rtld_symbols.c](../../matching/startup/rtld/rtld_symbols.c) | 136 | 136 | **0** |
| `c_string_length` | [rtld+0x20e0](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/20e0/rebuild) | [libc/memory.c](../../matching/startup/libc/memory.c) | 256 | 260 | 86 |
| `svc_output_debug_string` | [rtld+0x1fe8](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1fe8/rebuild) | [horizon/svc.c](../../matching/startup/horizon/svc.c) | 8 | 8 | **0** |
| `nn::init::Start` | [sdk+0x110dd0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/110dd0/rebuild) | [sdk/sdk_start.c](../../matching/startup/sdk/sdk_start.c) | 96 | 96 | **0** |
| `report_loader_failure` | [rtld+0x13b0](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/13b0/rebuild) | [rtld/rtld_diagnostics.c](../../matching/startup/rtld/rtld_diagnostics.c) | 56 | 56 | **0** |
| `module_rodata_has_offset_word` | [rtld+0x1930](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1930/rebuild) | [rtld/rtld_modules.c](../../matching/startup/rtld/rtld_modules.c) | 116 | 48 | 105 |
| `branch_to_move_bytes` | [rtld+0x2000](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/2000/rebuild) | [libc/memory.c](../../matching/startup/libc/memory.c) | 4 | 4 | **0** |
| `compare_c_strings` | [rtld+0x2440](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/2440/rebuild) | [libc/memory.c](../../matching/startup/libc/memory.c) | 204 | 220 | 187 |
| `resolve_plt_jump_slot` | [rtld+0x1760](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1760/rebuild) | [rtld/rtld_modules.c](../../matching/startup/rtld/rtld_modules.c) | 456 | 444 | 379 |
| `thunk_to_init_libc0_110e30` | [sdk+0x110e30](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/110e30/rebuild) | [sdk/sdk_start.c](../../matching/startup/sdk/sdk_start.c) | 4 | 4 | **0** |
| `set_loader_ready_flag` | [rtld+0x1a18](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1a18/rebuild) | [rtld/rtld_callbacks.c](../../matching/startup/rtld/rtld_callbacks.c) | 28 | 16 | 28 |
| `thunk_to_init_libc1_110e40` | [sdk+0x110e40](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/110e40/rebuild) | [sdk/sdk_start.c](../../matching/startup/sdk/sdk_start.c) | 4 | 4 | **0** |
| `thunk_to_init_libc2_110e50` | [sdk+0x110e50](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/110e50/rebuild) | [sdk/sdk_start.c](../../matching/startup/sdk/sdk_start.c) | 4 | 4 | **0** |
| `run_module_init_callbacks` | [rtld+0x1670](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1670/rebuild) | [rtld/rtld_callbacks.c](../../matching/startup/rtld/rtld_callbacks.c) | 104 | 104 | **0** |
| `run_module_fini_callbacks` | [rtld+0x16e0](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/16e0/rebuild) | [rtld/rtld_callbacks.c](../../matching/startup/rtld/rtld_callbacks.c) | 72 | 72 | **0** |
| `move_bytes` | [rtld+0x2200](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/2200/rebuild) | [libc/memory.c](../../matching/startup/libc/memory.c) | 556 | 384 | 537 |
| `nnosInitialize` | [sdk+0x149320](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/149320/rebuild) | [sdk/sdk_os_startup.c](../../matching/startup/sdk/sdk_os_startup.c) | 616 | 564 | 437 |
| `nninitInitializeSdkModule` | [sdk+0x110d60](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/110d60/rebuild) | [sdk/sdk_start.c](../../matching/startup/sdk/sdk_start.c) | 68 | 68 | **0** |
| `nninitStartup` | [main+0x360ab0](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/360ab0/rebuild) | [main/main_startup.c](../../matching/startup/main/main_startup.c) | 148 | 148 | 20 |
| `_init` | [sdk+0x400](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/400/rebuild) | [crt/module_startup.c](../../matching/startup/crt/module_startup.c) | 352 | 228 | 332 |
| `_init` | [subsdk1+0x20](https://asr-tanyi.github.io/EOWAnalysis/#fn/subsdk1/20/rebuild) | [crt/module_startup.c](../../matching/startup/crt/module_startup.c) | 352 | 228 | 330 |
| `_init` | [subsdk0+0x10](https://asr-tanyi.github.io/EOWAnalysis/#fn/subsdk0/10/rebuild) | [crt/module_startup.c](../../matching/startup/crt/module_startup.c) | 352 | 228 | 328 |
| `_init` | [main+0x10](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/10/rebuild) | [crt/module_startup.c](../../matching/startup/crt/module_startup.c) | 352 | 228 | 333 |
| `module_fini` | [rtld+0x1ea0](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1ea0/rebuild) | [crt/module_startup.c](../../matching/startup/crt/module_startup.c) | 96 | 92 | 61 |
| `_fini` | [main+0x170](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/170/rebuild) | [crt/module_startup.c](../../matching/startup/crt/module_startup.c) | 96 | 92 | 61 |
| `_fini` | [subsdk0+0x170](https://asr-tanyi.github.io/EOWAnalysis/#fn/subsdk0/170/rebuild) | [crt/module_startup.c](../../matching/startup/crt/module_startup.c) | 96 | 92 | 61 |
| `_fini` | [subsdk1+0x180](https://asr-tanyi.github.io/EOWAnalysis/#fn/subsdk1/180/rebuild) | [crt/module_startup.c](../../matching/startup/crt/module_startup.c) | 96 | 92 | 60 |
| `_fini` | [sdk+0x560](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/560/rebuild) | [crt/module_startup.c](../../matching/startup/crt/module_startup.c) | 96 | 92 | 61 |
| `nninitFinalizeSdkModule` | [sdk+0x110db0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/110db0/rebuild) | [sdk/sdk_start.c](../../matching/startup/sdk/sdk_start.c) | 4 | 4 | **0** |
| `nnosQuickExit` | [sdk+0x140f80](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/140f80/rebuild) | [sdk/sdk_start.c](../../matching/startup/sdk/sdk_start.c) | 12 | 12 | **0** |
| `_init_libc0` | [sdk+0x56b120](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/56b120/rebuild) | [sdk/sdk_start.c](../../matching/startup/sdk/sdk_start.c) | 4 | 4 | **0** |
| `query_process_regions` | [sdk+0x149654](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/149654/rebuild) | [sdk/os_regions.c](../../matching/startup/sdk/os_regions.c) | 288 | 288 | 58 |
| `construct_stack_address_allocator` | [sdk+0x149588](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/149588/rebuild) | [sdk/os_regions.c](../../matching/startup/sdk/os_regions.c) | 204 | 204 | 38 |
| `svc_query_memory` | [sdk+0x1754dc](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1754dc/rebuild) | [horizon/svc.c](../../matching/startup/horizon/svc.c) | 24 | 28 | 26 |
| `_init_libc1` | [sdk+0x56b130](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/56b130/rebuild) | [sdk/sdk_start.c](../../matching/startup/sdk/sdk_start.c) | 24 | 24 | **0** |
| `uses_nn_os_GetThreadAvailableCoreMask_14b5f0` | [sdk+0x14b5f0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/14b5f0/rebuild) | [sdk/sdk_start.c](../../matching/startup/sdk/sdk_start.c) | 20 | 20 | **0** |
| `allocate_thread_local_memory` | [main+0x360b44](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/360b44/rebuild) | [main/main_startup.c](../../matching/startup/main/main_startup.c) | 20 | 20 | **0** |
| `free_thread_local_memory` | [main+0x360b58](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/360b58/rebuild) | [main/main_startup.c](../../matching/startup/main/main_startup.c) | 24 | 24 | **0** |
| `_init_libc2` | [sdk+0x56b150](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/56b150/rebuild) | [sdk/sdk_start.c](../../matching/startup/sdk/sdk_start.c) | 4 | 4 | **0** |
| `finalize_module_atexit` | [rtld+0x1f00](https://asr-tanyi.github.io/EOWAnalysis/#fn/rtld/1f00/rebuild) | [crt/module_startup.c](../../matching/startup/crt/module_startup.c) | 184 | 184 | 49 |
| `finalize_module_atexit` | [main+0x260](https://asr-tanyi.github.io/EOWAnalysis/#fn/main/260/rebuild) | [crt/module_startup.c](../../matching/startup/crt/module_startup.c) | 184 | 184 | 47 |
| `finalize_module_atexit` | [subsdk0+0x260](https://asr-tanyi.github.io/EOWAnalysis/#fn/subsdk0/260/rebuild) | [crt/module_startup.c](../../matching/startup/crt/module_startup.c) | 184 | 184 | 49 |
| `finalize_module_atexit` | [subsdk1+0x270](https://asr-tanyi.github.io/EOWAnalysis/#fn/subsdk1/270/rebuild) | [crt/module_startup.c](../../matching/startup/crt/module_startup.c) | 184 | 184 | 49 |
| `finalize_module_atexit` | [sdk+0x650](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/650/rebuild) | [crt/module_startup.c](../../matching/startup/crt/module_startup.c) | 184 | 184 | 49 |
| `memset` | [sdk+0x5829e0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/5829e0/rebuild) | [libc/memory.c](../../matching/startup/libc/memory.c) | 204 | 196 | 104 |
| `nn::os::detail::RngManager::RngManager` | [sdk+0x1499cc](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1499cc/rebuild) | [sdk/os_rng.c](../../matching/startup/sdk/os_rng.c) | 132 | 132 | 31 |
| `svc_get_info` | [sdk+0x17566c](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/17566c/rebuild) | [horizon/svc.c](../../matching/startup/horizon/svc.c) | 24 | 32 | 29 |
| `nn::os::detail::AddressSpaceAllocatorBase<unsigned long, unsigned long>::AddressSpaceAllocatorBase` | [sdk+0x1456b0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1456b0/rebuild) | [sdk/os_regions.c](../../matching/startup/sdk/os_regions.c) | 228 | 216 | 161 |
| `nn::os::detail::ThreadManager::ThreadManager` | [sdk+0x142104](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/142104/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 196 | 196 | 94 |
| `nn::os::detail::TlsManager::TlsManager` | [sdk+0x144bc4](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/144bc4/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 104 | 52 | 79 |
| `nn::os::detail::InternalCriticalSectionImplByHorizon::InternalCriticalSectionImplByHorizon` | [sdk+0x1497ec](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1497ec/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 8 | 8 | **0** |
| `nn::os::detail::VammManager::VammManager` | [sdk+0x145a48](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/145a48/rebuild) | [sdk/os_regions.c](../../matching/startup/sdk/os_regions.c) | 48 | 48 | **0** |
| `nn::os::QueryMemoryInfo` | [sdk+0x143650](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/143650/rebuild) | [sdk/sdk_os_startup.c](../../matching/startup/sdk/sdk_os_startup.c) | 4 | 4 | **0** |
| `__memcpy_device` | [sdk+0x582710](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/582710/rebuild) | [libc/sdk_libc.c](../../matching/startup/libc/sdk_libc.c) | 4 | 4 | **0** |
| `isspace` | [sdk+0x58c340](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/58c340/rebuild) | [libc/sdk_libc.c](../../matching/startup/libc/sdk_libc.c) | 20 | 20 | **0** |
| `nn::os::SetHostArgc` | [sdk+0x1435c0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1435c0/rebuild) | [sdk/os_arguments.c](../../matching/startup/sdk/os_arguments.c) | 12 | 12 | **0** |
| `nn::os::SetHostArgv` | [sdk+0x1435e0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1435e0/rebuild) | [sdk/os_arguments.c](../../matching/startup/sdk/os_arguments.c) | 12 | 12 | **0** |
| `nn::os::SetUserExceptionHandler` | [sdk+0x144460](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/144460/rebuild) | [sdk/os_arguments.c](../../matching/startup/sdk/os_arguments.c) | 72 | 72 | 40 |
| `run_libc_init_hooks` | [sdk+0x5b18b0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/5b18b0/rebuild) | [libc/sdk_libc.c](../../matching/startup/libc/sdk_libc.c) | 24 | 24 | **0** |
| `initialize_libc_random_state` | [sdk+0x56b160](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/56b160/rebuild) | [libc/sdk_libc.c](../../matching/startup/libc/sdk_libc.c) | 92 | 88 | 61 |
| `nndiagStartup` | [sdk+0x9dab0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/9dab0/rebuild) | [sdk/services.c](../../matching/startup/sdk/services.c) | 4 | 4 | **0** |
| `publish_startup_core_mask` | [sdk+0x14c820](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/14c820/rebuild) | [sdk/services.c](../../matching/startup/sdk/services.c) | 204 | 220 | 153 |
| `nn::os::InitializeVirtualAddressMemory` | [sdk+0x144730](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/144730/rebuild) | [sdk/os_regions.c](../../matching/startup/sdk/os_regions.c) | 16 | 16 | **0** |
| `nn::oe::Initialize` | [sdk+0x406cf0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/406cf0/rebuild) | [sdk/services.c](../../matching/startup/sdk/services.c) | 76 | 76 | 12 |
| `nn::aoc::Initialize` | [sdk+0x1e6d50](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1e6d50/rebuild) | [sdk/services.c](../../matching/startup/sdk/services.c) | 4 | 4 | **0** |
| `nn::err::InitializeContextWriterApi` | [sdk+0x36f9c0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/36f9c0/rebuild) | [sdk/error_context.c](../../matching/startup/sdk/error_context.c) | 352 | 352 | 171 |
| `nn::fs::InitializeForApplication` | [sdk+0xc3340](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/c3340/rebuild) | [sdk/services.c](../../matching/startup/sdk/services.c) | 56 | 52 | 47 |
| `nn::fs::SetLocalApplicationAccessLog` | [sdk+0xf4270](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/f4270/rebuild) | [sdk/services.c](../../matching/startup/sdk/services.c) | 12 | 12 | **0** |
| `nn::pctl::Initialize` | [sdk+0x40ce30](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/40ce30/rebuild) | [sdk/services.c](../../matching/startup/sdk/services.c) | 4 | 4 | **0** |
| `nn::fs::SetResultHandledByApplication` | [sdk+0xf5fb0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/f5fb0/rebuild) | [sdk/services.c](../../matching/startup/sdk/services.c) | 12 | 12 | **0** |
| `nn::diag::InitializeApplicationAbortObserver` | [sdk+0x357330](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/357330/rebuild) | [sdk/services.c](../../matching/startup/sdk/services.c) | 52 | 52 | **0** |
| `nntimeStartup` | [sdk+0x43ead0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/43ead0/rebuild) | [sdk/services.c](../../matching/startup/sdk/services.c) | 48 | 48 | **0** |
| `nn::os::SetMemoryHeapSize` | [sdk+0x143e10](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/143e10/rebuild) | [sdk/allocator.c](../../matching/startup/sdk/allocator.c) | 20 | 20 | **0** |
| `nn::os::AllocateMemoryBlock` | [sdk+0x143e50](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/143e50/rebuild) | [sdk/allocator.c](../../matching/startup/sdk/allocator.c) | 24 | 24 | **0** |
| `nn::mem::StandardAllocator::StandardAllocator` | [sdk+0x137468](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/137468/rebuild) | [sdk/allocator.c](../../matching/startup/sdk/allocator.c) | 32 | 32 | **0** |
| `nn::mem::StandardAllocator::Initialize` | [sdk+0x1374d4](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1374d4/rebuild) | [sdk/allocator.c](../../matching/startup/sdk/allocator.c) | 200 | 204 | 121 |
| `nn::os::SetMemoryAllocatorForThreadLocal` | [sdk+0x144520](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/144520/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 64 | 52 | 54 |
| `nn::ro::ProtectRelro` | [sdk+0x1505b0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1505b0/rebuild) | [sdk/ro.c](../../matching/startup/sdk/ro.c) | 304 | 272 | 271 |
| `nn::os::QuickExit` | [sdk+0x140cc0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/140cc0/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 24 | 24 | **0** |
| `nn::diag::detail::AbortImpl` | [sdk+0x9bed0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/9bed0/rebuild) | [sdk/services.c](../../matching/startup/sdk/services.c) | 40 | 40 | **0** |
| `query_vamm_alias_region` | [sdk+0x145a78](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/145a78/rebuild) | [sdk/os_regions.c](../../matching/startup/sdk/os_regions.c) | 160 | 176 | 145 |
| `libc_init_hook` | [sdk+0x5b18f0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/5b18f0/rebuild) | [libc/sdk_libc.c](../../matching/startup/libc/sdk_libc.c) | 4 | 4 | **0** |
| `nn::os::GetThreadAvailableCoreMask` | [sdk+0x140ca0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/140ca0/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 16 | 16 | **0** |
| `initialize_error_context_work_buffer` | [sdk+0x3712f4](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/3712f4/rebuild) | [sdk/error_context.c](../../matching/startup/sdk/error_context.c) | 608 | 468 | 527 |
| `handle_error_context_hipc_error` | [sdk+0x371560](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/371560/rebuild) | [sdk/error_context.c](../../matching/startup/sdk/error_context.c) | 88 | 84 | 70 |
| `observe_application_abort` | [sdk+0x357370](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/357370/rebuild) | [sdk/services.c](../../matching/startup/sdk/services.c) | 56 | 56 | 34 |
| `select_startup_runtime_handler` | [sdk+0x91c4c](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/91c4c/rebuild) | [sdk/services.c](../../matching/startup/sdk/services.c) | 108 | 96 | 84 |
| `finalize_thread_heap` | [sdk+0x1375a0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1375a0/rebuild) | [sdk/allocator.c](../../matching/startup/sdk/allocator.c) | 12 | 12 | **0** |
| `nn::mem::StandardAllocator::Allocate` | [sdk+0x1375f0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1375f0/rebuild) | [sdk/allocator.c](../../matching/startup/sdk/allocator.c) | 300 | 288 | 255 |
| `nn::mem::StandardAllocator::Free` | [sdk+0x137724](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/137724/rebuild) | [sdk/allocator.c](../../matching/startup/sdk/allocator.c) | 132 | 136 | 105 |
| `svc_set_memory_permission` | [sdk+0x1754bc](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1754bc/rebuild) | [horizon/svc.c](../../matching/startup/horizon/svc.c) | 8 | 8 | **0** |
| `svc_set_memory_attribute` | [sdk+0x1754c4](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1754c4/rebuild) | [horizon/svc.c](../../matching/startup/horizon/svc.c) | 8 | 8 | **0** |
| `exit_thread_manager` | [sdk+0x140cd8](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/140cd8/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 12 | 12 | **0** |
| `nn::util::TinyMt::Initialize` | [sdk+0x86920](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/86920/rebuild) | [sdk/os_rng.c](../../matching/startup/sdk/os_rng.c) | 580 | 484 | 510 |
| `nn::os::detail::ThreadManagerImplByHorizon::ThreadManagerImplByHorizon` | [sdk+0x147e8c](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/147e8c/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 204 | 204 | 44 |
| `nn::os::detail::InternalCriticalSectionImplByHorizon::Enter` | [sdk+0x1497fc](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1497fc/rebuild) | [sdk/os_locks.c](../../matching/startup/sdk/os_locks.c) | 152 | 144 | 115 |
| `nn::os::detail::InternalCriticalSectionImplByHorizon::Leave` | [sdk+0x1498e0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1498e0/rebuild) | [sdk/os_locks.c](../../matching/startup/sdk/os_locks.c) | 92 | 80 | 56 |
| `nn::os::InitializeReaderWriterLock` | [sdk+0x13f610](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/13f610/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 80 | 80 | **0** |
| `nn::os::detail::DebugImplByHorizon::QueryMemoryInfo` | [sdk+0x14705c](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/14705c/rebuild) | [sdk/sdk_os_startup.c](../../matching/startup/sdk/sdk_os_startup.c) | 192 | 192 | 89 |
| `__memcpy_aarch64` | [sdk+0x5b0d00](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/5b0d00/rebuild) | [libc/memory.c](../../matching/startup/libc/memory.c) | 556 | 384 | 537 |
| `nn::os::SdkMutexType::Lock` | [sdk+0x13f988](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/13f988/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 44 | 44 | **0** |
| `nn::os::SdkMutexType::Unlock` | [sdk+0x13f9e0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/13f9e0/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 44 | 44 | **0** |
| `nn::diag::detail::AbortImpl` | [sdk+0x9beb0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/9beb0/rebuild) | [sdk/services.c](../../matching/startup/sdk/services.c) | 32 | 32 | 7 |
| `nn::os::detail::VammManager::InitializeIfEnabled` | [sdk+0x145b18](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/145b18/rebuild) | [sdk/os_regions.c](../../matching/startup/sdk/os_regions.c) | 148 | 144 | 128 |
| `nn::sf::hipc::SetHipcErrorHandlerOnClient` | [sdk+0x152060](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/152060/rebuild) | [sdk/error_context.c](../../matching/startup/sdk/error_context.c) | 12 | 12 | **0** |
| `nn::diag::InitializeSdkAbortObserverHolder` | [sdk+0x9d890](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/9d890/rebuild) | [sdk/services.c](../../matching/startup/sdk/services.c) | 12 | 12 | **0** |
| `nn::diag::RegisterSdkAbortObserver` | [sdk+0x9d8a0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/9d8a0/rebuild) | [sdk/services.c](../../matching/startup/sdk/services.c) | 88 | 76 | 75 |
| `nn::time::Initialize` | [sdk+0x43ee40](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/43ee40/rebuild) | [sdk/services.c](../../matching/startup/sdk/services.c) | 8 | 8 | **0** |
| `nn::os::detail::MemoryHeapManager::SetHeapSize` | [sdk+0x1451a0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1451a0/rebuild) | [sdk/heap_manager.c](../../matching/startup/sdk/heap_manager.c) | 544 | 524 | 444 |
| `nn::os::detail::MemoryHeapManager::AllocateFromHeap` | [sdk+0x1453c0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1453c0/rebuild) | [sdk/heap_manager.c](../../matching/startup/sdk/heap_manager.c) | 312 | 260 | 237 |
| `nn::nlibsdk::heap::CentralHeap::Init` | [sdk+0x1357d4](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1357d4/rebuild) | [sdk/allocator.c](../../matching/startup/sdk/allocator.c) | 392 | 332 | 313 |
| `nn::os::IsVirtualAddressMemoryEnabled` | [sdk+0x1447f0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1447f0/rebuild) | [sdk/os_regions.c](../../matching/startup/sdk/os_regions.c) | 16 | 16 | **0** |
| `nn::os::SdkAllocateTlsSlot` | [sdk+0x143af0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/143af0/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 64 | 56 | 47 |
| `exit_process_with_zero_status` | [sdk+0x140ce4](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/140ce4/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 16 | 16 | **0** |
| `svc_get_thread_priority` | [sdk+0x17552c](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/17552c/rebuild) | [horizon/svc.c](../../matching/startup/horizon/svc.c) | 24 | 32 | 29 |
| `svc_get_thread_id` | [sdk+0x175644](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/175644/rebuild) | [horizon/svc.c](../../matching/startup/horizon/svc.c) | 24 | 32 | 29 |
| `svc_arbitrate_lock` | [sdk+0x1755e4](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1755e4/rebuild) | [horizon/svc.c](../../matching/startup/horizon/svc.c) | 8 | 8 | **0** |
| `svc_arbitrate_unlock` | [sdk+0x1755ec](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1755ec/rebuild) | [horizon/svc.c](../../matching/startup/horizon/svc.c) | 8 | 8 | **0** |
| `nn::os::detail::ThreadManagerImplByHorizon::GetThreadAvailableCoreMask` | [sdk+0x1487b0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1487b0/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 68 | 68 | 11 |
| `initialize_vamm_allocator` | [sdk+0x145bec](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/145bec/rebuild) | [sdk/vamm.c](../../matching/startup/sdk/vamm.c) | 244 | 244 | 194 |
| `nn::lmem::CreateUnitHeap` | [sdk+0x111ce0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/111ce0/rebuild) | [sdk/lmem.c](../../matching/startup/sdk/lmem.c) | 76 | 76 | 6 |
| `nn::lmem::CreateExpHeap` | [sdk+0x110fd0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/110fd0/rebuild) | [sdk/lmem.c](../../matching/startup/sdk/lmem.c) | 60 | 60 | **0** |
| `nn::err::detail::ContextSeriesArray::AttachStorage` | [sdk+0x36e7a0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/36e7a0/rebuild) | [sdk/error_context.c](../../matching/startup/sdk/error_context.c) | 80 | 76 | 50 |
| `nn::err::GetContextDescriptorFromResult` | [sdk+0x36c780](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/36c780/rebuild) | [sdk/error_context.c](../../matching/startup/sdk/error_context.c) | 28 | 20 | 26 |
| `nn::err::detail::ContextApiImpl::InheritRegisteredContextDescriptor` | [sdk+0x36e3e0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/36e3e0/rebuild) | [sdk/error_context.c](../../matching/startup/sdk/error_context.c) | 32 | 20 | 26 |
| `nn::detail::UnexpectedDefaultImpl` | [sdk+0x9cf10](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/9cf10/rebuild) | [sdk/services.c](../../matching/startup/sdk/services.c) | 28 | 28 | 6 |
| `nn::os::GetTlsValue` | [sdk+0x143b50](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/143b50/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 20 | 20 | **0** |
| `nn::nlibsdk::heap::CachedHeap::Reset` | [sdk+0x137354](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/137354/rebuild) | [sdk/allocator.c](../../matching/startup/sdk/allocator.c) | 48 | 48 | 10 |
| `nn::nlibsdk::heap::CachedHeap::Alloc` | [sdk+0x136fac](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/136fac/rebuild) | [sdk/allocator.c](../../matching/startup/sdk/allocator.c) | 120 | 92 | 88 |
| `nn::nlibsdk::heap::CachedHeap::Release` | [sdk+0x137384](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/137384/rebuild) | [sdk/allocator.c](../../matching/startup/sdk/allocator.c) | 16 | 16 | **0** |
| `nn::os::SetTlsValue` | [sdk+0x143b70](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/143b70/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 20 | 20 | **0** |
| `nn::nlibsdk::heap::CachedHeap::Finalize` | [sdk+0x137328](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/137328/rebuild) | [sdk/allocator.c](../../matching/startup/sdk/allocator.c) | 44 | 44 | **0** |
| `nn::nlibsdk::heap::CentralHeap::MakeCache` | [sdk+0x1359c4](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1359c4/rebuild) | [sdk/allocator.c](../../matching/startup/sdk/allocator.c) | 268 | 240 | 232 |
| `nn::nlibsdk::heap::CentralHeap::Alloc` | [sdk+0x135ad0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/135ad0/rebuild) | [sdk/allocator.c](../../matching/startup/sdk/allocator.c) | 540 | 512 | 492 |
| `nn::nlibsdk::heap::CachedHeap::Free` | [sdk+0x137044](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/137044/rebuild) | [sdk/allocator.c](../../matching/startup/sdk/allocator.c) | 32 | 28 | 27 |
| `nn::nlibsdk::heap::CentralHeap::Free` | [sdk+0x135cec](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/135cec/rebuild) | [sdk/allocator.c](../../matching/startup/sdk/allocator.c) | 364 | 296 | 317 |
| `nn::util::TinyMt::FinalizeInitialization` | [sdk+0x86738](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/86738/rebuild) | [sdk/os_rng.c](../../matching/startup/sdk/os_rng.c) | 476 | 472 | 361 |
| `nn::os::detail::SetupThreadObjectUnsafe` | [sdk+0x1417c0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1417c0/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 232 | 196 | 170 |
| `nn::os::detail::InternalConditionVariableImplByHorizon::InternalConditionVariableImplByHorizon` | [sdk+0x1491a0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1491a0/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 8 | 8 | **0** |
| `nn::os::detail::InternalCriticalSectionImplByHorizon::IsLockedByCurrentThread` | [sdk+0x14993c](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/14993c/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 32 | 32 | 17 |
| `nn::os::AcquireWriteLock` | [sdk+0x13f6a0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/13f6a0/rebuild) | [sdk/os_locks.c](../../matching/startup/sdk/os_locks.c) | 4 | 4 | **0** |
| `nn::os::ReleaseWriteLock` | [sdk+0x13f6c0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/13f6c0/rebuild) | [sdk/os_locks.c](../../matching/startup/sdk/os_locks.c) | 36 | 36 | **0** |
| `svc_map_physical_memory` | [sdk+0x17568c](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/17568c/rebuild) | [horizon/svc.c](../../matching/startup/horizon/svc.c) | 8 | 8 | **0** |
| `allocate_vamm_range` | [sdk+0x146b90](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/146b90/rebuild) | [sdk/vamm.c](../../matching/startup/sdk/vamm.c) | 164 | 164 | 98 |
| `insert_vamm_range` | [sdk+0x1468f0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1468f0/rebuild) | [sdk/vamm.c](../../matching/startup/sdk/vamm.c) | 672 | 352 | 613 |
| `nn::os::GetCurrentThread` | [sdk+0x140b10](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/140b10/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 12 | 12 | **0** |
| `nn::os::detail::MemoryHeapManagerImplByHorizon::SetHeapSize` | [sdk+0x148ee4](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/148ee4/rebuild) | [sdk/heap_manager.c](../../matching/startup/sdk/heap_manager.c) | 104 | 100 | 66 |
| `nn::nlibsdk::heap::TlsHeapCentral::TlsHeapCentral` | [sdk+0x130244](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/130244/rebuild) | [sdk/allocator.c](../../matching/startup/sdk/allocator.c) | 12 | 12 | **0** |
| `nn::nlibsdk::heap::TlsHeapCentral::Init` | [sdk+0x130680](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/130680/rebuild) | [sdk/tls_heap.c](../../matching/startup/sdk/tls_heap.c) | 1108 | 744 | 1011 |
| `nn::nlibsdk::heap::TlsHeapCentral::~TlsHeapCentral` | [sdk+0x130250](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/130250/rebuild) | [sdk/allocator.c](../../matching/startup/sdk/allocator.c) | 20 | 16 | 16 |
| `nnmem_nlib_virtual_alloc` | [sdk+0x127b60](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/127b60/rebuild) | [sdk/nlib_memory.c](../../matching/startup/sdk/nlib_memory.c) | 212 | 200 | 124 |
| `nnmem_nlib_virtual_free` | [sdk+0x1281f0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1281f0/rebuild) | [sdk/nlib_memory.c](../../matching/startup/sdk/nlib_memory.c) | 216 | 184 | 130 |
| `nnmem_nlib_physical_alloc` | [sdk+0x1282d0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1282d0/rebuild) | [sdk/nlib_memory.c](../../matching/startup/sdk/nlib_memory.c) | 308 | 192 | 279 |
| `nn::os::detail::VammManager::IsVirtualAddressMemoryEnabled` | [sdk+0x145bac](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/145bac/rebuild) | [sdk/os_regions.c](../../matching/startup/sdk/os_regions.c) | 64 | 64 | 27 |
| `nn::os::detail::TlsManager::AllocateTlsSlot` | [sdk+0x144df8](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/144df8/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 228 | 220 | 195 |
| `quick_exit` | [sdk+0x58d790](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/58d790/rebuild) | [libc/sdk_libc.c](../../matching/startup/libc/sdk_libc.c) | 28 | 28 | **0** |
| `nn::lmem::detail::CreateUnitHeap` | [sdk+0x113180](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/113180/rebuild) | [sdk/lmem.c](../../matching/startup/sdk/lmem.c) | 476 | 324 | 415 |
| `nn::os::InitializeMutex` | [sdk+0x13f430](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/13f430/rebuild) | [sdk/os_locks.c](../../matching/startup/sdk/os_locks.c) | 72 | 72 | 12 |
| `nn::lmem::detail::CreateExpHeap` | [sdk+0x112160](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/112160/rebuild) | [sdk/lmem.c](../../matching/startup/sdk/lmem.c) | 148 | 156 | 104 |
| `nn::os::SdkRecursiveMutexType::Lock` | [sdk+0x13fa34](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/13fa34/rebuild) | [sdk/os_locks.c](../../matching/startup/sdk/os_locks.c) | 64 | 64 | **0** |
| `nn::os::SdkRecursiveMutexType::Unlock` | [sdk+0x13facc](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/13facc/rebuild) | [sdk/os_locks.c](../../matching/startup/sdk/os_locks.c) | 72 | 72 | **0** |
| `nn::err::detail::ContextWriterClientImpl::InheritRegisteredContextDescriptor` | [sdk+0x36f40c](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/36f40c/rebuild) | [sdk/error_context.c](../../matching/startup/sdk/error_context.c) | 12 | 4 | 12 |
| `svc_set_heap_size` | [sdk+0x1754a4](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1754a4/rebuild) | [horizon/svc.c](../../matching/startup/horizon/svc.c) | 24 | 28 | 25 |
| `initialize_nlib_memory_mode` | [sdk+0x127c40](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/127c40/rebuild) | [sdk/nlib_memory.c](../../matching/startup/sdk/nlib_memory.c) | 32 | 32 | **0** |
| `convert_nlib_memory_error` | [sdk+0x127c60](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/127c60/rebuild) | [sdk/nlib_memory.c](../../matching/startup/sdk/nlib_memory.c) | 1420 | 1092 | 1291 |
| `tls_slot_noop_destructor` | [sdk+0x144ee0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/144ee0/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 4 | 4 | **0** |
| `nn::nlibsdk::heap::TlsHeapCache::GetMalloc0Ptr` | [sdk+0x12f87c](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/12f87c/rebuild) | [sdk/allocator.c](../../matching/startup/sdk/allocator.c) | 12 | 12 | **0** |
| `pthread_mutex_trylock` | [sdk+0x14b740](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/14b740/rebuild) | [sdk/os_pthread.c](../../matching/startup/sdk/os_pthread.c) | 184 | 176 | 151 |
| `nn::nlibsdk::heap::TlsHeapCentral::LockMutexSlow_` | [sdk+0x12f890](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/12f890/rebuild) | [sdk/tls_heap.c](../../matching/startup/sdk/tls_heap.c) | 136 | 128 | 92 |
| `pthread_mutex_unlock` | [sdk+0x14b800](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/14b800/rebuild) | [sdk/os_pthread.c](../../matching/startup/sdk/os_pthread.c) | 140 | 104 | 125 |
| `nn::nlibsdk::heap::NotNMallocPtrError` | [sdk+0x1357c0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1357c0/rebuild) | [sdk/allocator.c](../../matching/startup/sdk/allocator.c) | 4 | 4 | **0** |
| `run_quick_exit_callbacks` | [sdk+0x56b220](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/56b220/rebuild) | [libc/sdk_libc.c](../../matching/startup/libc/sdk_libc.c) | 116 | 108 | 94 |
| `nn::os::detail::ReaderWriterLockImplByHorizon::AcquireWriteLock` | [sdk+0x14a230](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/14a230/rebuild) | [sdk/os_locks.c](../../matching/startup/sdk/os_locks.c) | 480 | 484 | 443 |
| `nn::os::detail::ReaderWriterLockImplByHorizon::ReleaseWriteLock` | [sdk+0x14a4b0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/14a4b0/rebuild) | [sdk/os_locks.c](../../matching/startup/sdk/os_locks.c) | 264 | 192 | 205 |
| `nn::lmem::AllocateFromUnitHeap` | [sdk+0x111e10](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/111e10/rebuild) | [sdk/lmem.c](../../matching/startup/sdk/lmem.c) | 112 | 104 | 83 |
| `nn::lmem::ExtendUnitHeapArea` | [sdk+0x111db0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/111db0/rebuild) | [sdk/lmem.c](../../matching/startup/sdk/lmem.c) | 84 | 84 | 10 |
| `pthread_mutex_init` | [sdk+0x14b610](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/14b610/rebuild) | [sdk/os_pthread.c](../../matching/startup/sdk/os_pthread.c) | 88 | 84 | 65 |
| `pthread_mutex_destroy` | [sdk+0x14b670](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/14b670/rebuild) | [sdk/os_pthread.c](../../matching/startup/sdk/os_pthread.c) | 12 | 12 | **0** |
| `pthread_once` | [sdk+0x14cee0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/14cee0/rebuild) | [sdk/os_pthread.c](../../matching/startup/sdk/os_pthread.c) | 140 | 124 | 113 |
| `nn::os::AllocateAddressRegion` | [sdk+0x144740](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/144740/rebuild) | [sdk/vamm.c](../../matching/startup/sdk/vamm.c) | 24 | 24 | **0** |
| `initialize_nlib_error_slot` | [sdk+0x127980](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/127980/rebuild) | [sdk/nlib_memory.c](../../matching/startup/sdk/nlib_memory.c) | 16 | 16 | **0** |
| `nn::os::SetMemoryPermission` | [sdk+0x140d60](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/140d60/rebuild) | [sdk/memory_state.c](../../matching/startup/sdk/memory_state.c) | 4 | 4 | **0** |
| `nn::os::FreeAddressRegion` | [sdk+0x1447a0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1447a0/rebuild) | [sdk/vamm.c](../../matching/startup/sdk/vamm.c) | 20 | 20 | **0** |
| `nn::os::FreeMemoryBlock` | [sdk+0x143e70](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/143e70/rebuild) | [sdk/heap_manager.c](../../matching/startup/sdk/heap_manager.c) | 64 | 68 | 57 |
| `nn::os::AllocateMemoryPages` | [sdk+0x144780](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/144780/rebuild) | [sdk/vamm.c](../../matching/startup/sdk/vamm.c) | 24 | 24 | **0** |
| `nn::os::detail::TlsManager::SearchUnusedTlsSlotUnsafe` | [sdk+0x144948](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/144948/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 636 | 512 | 489 |
| `nn::os::detail::ThreadManager::SetZeroToAllThreadsTlsSafe` | [sdk+0x142010](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/142010/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 104 | 92 | 78 |
| `lock_quick_exit_callbacks` | [sdk+0x56ed80](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/56ed80/rebuild) | [libc/sdk_libc.c](../../matching/startup/libc/sdk_libc.c) | 4 | 4 | **0** |
| `unlock_quick_exit_callbacks` | [sdk+0x56ed90](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/56ed90/rebuild) | [libc/sdk_libc.c](../../matching/startup/libc/sdk_libc.c) | 4 | 4 | **0** |
| `_Exit` | [sdk+0x56b1e0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/56b1e0/rebuild) | [libc/sdk_libc.c](../../matching/startup/libc/sdk_libc.c) | 12 | 12 | **0** |
| `nn::lmem::detail::InitHeapHead` | [sdk+0x112040](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/112040/rebuild) | [sdk/lmem.c](../../matching/startup/sdk/lmem.c) | 16 | 16 | **0** |
| `nn::os::SdkMutexType::IsLockedByCurrentThread` | [sdk+0x13f980](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/13f980/rebuild) | [sdk/os_locks.c](../../matching/startup/sdk/os_locks.c) | 4 | 4 | **0** |
| `nn::os::SdkMutexType::TryLock` | [sdk+0x13f9b4](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/13f9b4/rebuild) | [sdk/os_locks.c](../../matching/startup/sdk/os_locks.c) | 44 | 44 | **0** |
| `nnmem_nlib_threadpool_notify` | [sdk+0x12d170](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/12d170/rebuild) | [sdk/tls_heap.c](../../matching/startup/sdk/tls_heap.c) | 96 | 96 | **0** |
| `pthread_mutex_lock` | [sdk+0x14b680](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/14b680/rebuild) | [sdk/os_pthread.c](../../matching/startup/sdk/os_pthread.c) | 188 | 128 | 156 |
| `nnmem_nlib_debug_break` | [sdk+0x128f40](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/128f40/rebuild) | [sdk/allocator.c](../../matching/startup/sdk/allocator.c) | 8 | 8 | **0** |
| `lock_libc_mutex` | [sdk+0x5b15a0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/5b15a0/rebuild) | [libc/sdk_libc.c](../../matching/startup/libc/sdk_libc.c) | 4 | 4 | **0** |
| `unlock_libc_mutex` | [sdk+0x5b15b0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/5b15b0/rebuild) | [libc/sdk_libc.c](../../matching/startup/libc/sdk_libc.c) | 4 | 4 | **0** |
| `exit_libc_process` | [sdk+0x5b1600](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/5b1600/rebuild) | [libc/sdk_libc.c](../../matching/startup/libc/sdk_libc.c) | 12 | 12 | **0** |
| `nn::os::detail::InternalConditionVariableImplByHorizon::Wait` | [sdk+0x1491d8](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1491d8/rebuild) | [sdk/os_locks.c](../../matching/startup/sdk/os_locks.c) | 108 | 108 | 18 |
| `nn::os::detail::InternalConditionVariableImplByHorizon::Signal` | [sdk+0x1491b0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1491b0/rebuild) | [sdk/os_locks.c](../../matching/startup/sdk/os_locks.c) | 20 | 20 | **0** |
| `nn::os::detail::InternalConditionVariableImplByHorizon::Broadcast` | [sdk+0x1491c4](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1491c4/rebuild) | [sdk/os_locks.c](../../matching/startup/sdk/os_locks.c) | 20 | 20 | **0** |
| `nn::lmem::detail::AllocFromUnitHeap` | [sdk+0x113440](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/113440/rebuild) | [sdk/lmem.c](../../matching/startup/sdk/lmem.c) | 36 | 36 | **0** |
| `nn::os::LockMutex` | [sdk+0x13f490](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/13f490/rebuild) | [sdk/os_locks.c](../../matching/startup/sdk/os_locks.c) | 80 | 80 | 14 |
| `nn::os::UnlockMutex` | [sdk+0x13f550](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/13f550/rebuild) | [sdk/os_locks.c](../../matching/startup/sdk/os_locks.c) | 32 | 32 | **0** |
| `nn::lmem::detail::ExtendUnitHeapArea` | [sdk+0x113380](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/113380/rebuild) | [sdk/lmem.c](../../matching/startup/sdk/lmem.c) | 192 | 152 | 174 |
| `nn::os::SdkMutexType::Initialize` | [sdk+0x13f984](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/13f984/rebuild) | [sdk/os_locks.c](../../matching/startup/sdk/os_locks.c) | 4 | 4 | **0** |
| `nn::os::detail::VammManager::AllocateAddressRegion` | [sdk+0x145ce0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/145ce0/rebuild) | [sdk/vamm.c](../../matching/startup/sdk/vamm.c) | 376 | 368 | 322 |
| `nn::os::AllocateTlsSlot` | [sdk+0x143aa0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/143aa0/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 68 | 56 | 44 |
| `nn::os::detail::SetMemoryPermissionImpl` | [sdk+0x148f50](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/148f50/rebuild) | [sdk/memory_state.c](../../matching/startup/sdk/memory_state.c) | 396 | 188 | 357 |
| `nn::os::detail::VammManager::FreeAddressRegion` | [sdk+0x1465c0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1465c0/rebuild) | [sdk/vamm.c](../../matching/startup/sdk/vamm.c) | 264 | 260 | 226 |
| `nn::os::detail::MemoryHeapManager::ReleaseToHeap` | [sdk+0x145500](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/145500/rebuild) | [sdk/heap_manager.c](../../matching/startup/sdk/heap_manager.c) | 432 | 408 | 361 |
| `nn::os::detail::VammManager::AllocateMemoryPages` | [sdk+0x146430](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/146430/rebuild) | [sdk/vamm.c](../../matching/startup/sdk/vamm.c) | 388 | 376 | 325 |
| `svc_wait_process_wide_key` | [sdk+0x1755f4](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1755f4/rebuild) | [horizon/svc.c](../../matching/startup/horizon/svc.c) | 8 | 8 | **0** |
| `svc_signal_process_wide_key` | [sdk+0x1755fc](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1755fc/rebuild) | [horizon/svc.c](../../matching/startup/horizon/svc.c) | 8 | 8 | **0** |
| `svc_unmap_physical_memory` | [sdk+0x175694](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/175694/rebuild) | [horizon/svc.c](../../matching/startup/horizon/svc.c) | 8 | 8 | **0** |
| `nn::os::detail::InternalCriticalSectionImplByHorizon::TryEnter` | [sdk+0x1498a0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1498a0/rebuild) | [sdk/os_locks.c](../../matching/startup/sdk/os_locks.c) | 52 | 48 | 39 |
| `pthread_getspecific` | [sdk+0x14af10](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/14af10/rebuild) | [sdk/os_pthread.c](../../matching/startup/sdk/os_pthread.c) | 92 | 100 | 88 |
| `nnosExitProcess` | [sdk+0x1446b0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1446b0/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 24 | 24 | **0** |
| `nn::os::detail::InternalCriticalSectionImplByHorizon::Initialize` | [sdk+0x1497f4](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1497f4/rebuild) | [sdk/os_locks.c](../../matching/startup/sdk/os_locks.c) | 8 | 8 | **0** |
| `nn::os::SetMemoryAttribute` | [sdk+0x140d70](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/140d70/rebuild) | [sdk/memory_state.c](../../matching/startup/sdk/memory_state.c) | 4 | 4 | **0** |
| `nn::os::AcquireReadLock` | [sdk+0x13f670](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/13f670/rebuild) | [sdk/os_locks.c](../../matching/startup/sdk/os_locks.c) | 4 | 4 | **0** |
| `nn::os::ReleaseReadLock` | [sdk+0x13f690](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/13f690/rebuild) | [sdk/os_locks.c](../../matching/startup/sdk/os_locks.c) | 4 | 4 | **0** |
| `exit_process_from_thread_manager` | [sdk+0x1446c8](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1446c8/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 12 | 12 | **0** |
| `exit_process_or_abort` | [sdk+0x1446d4](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1446d4/rebuild) | [sdk/os_thread.c](../../matching/startup/sdk/os_thread.c) | 16 | 16 | **0** |
| `nn::os::detail::SetMemoryAttributeImpl` | [sdk+0x1490e0](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1490e0/rebuild) | [sdk/memory_state.c](../../matching/startup/sdk/memory_state.c) | 192 | 184 | 160 |
| `svc_exit_process` | [sdk+0x1754f4](https://asr-tanyi.github.io/EOWAnalysis/#fn/sdk/1754f4/rebuild) | [horizon/svc.c](../../matching/startup/horizon/svc.c) | 8 | 8 | **0** |

Run `python tools/match_startup.py` after [indexing the ExeFS](../../README.md#reproduce-the-analysis) to save the call walk, instruction diffs and linked candidates. [Linker bindings](../../matching/startup/layout.json) · [Entry adapter](../../matching/startup/rtld/rtld_entry.S)
