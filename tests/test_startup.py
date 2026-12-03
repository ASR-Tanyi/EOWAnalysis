from contextlib import closing
import importlib.util
from pathlib import Path
import sqlite3
import struct
import sys
import tempfile
import unittest

if any(importlib.util.find_spec(m) is None for m in ("capstone", "elftools", "unicorn")):
    raise unittest.SkipTest("requires requirements-rebuild.txt")

from elftools.elf.elffile import ELFFile
from unicorn import Uc, UC_ARCH_ARM64, UC_HOOK_CODE, UC_MODE_ARM
from unicorn import arm64_const as registers

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from images import BASE, ROOT, Image
from match_startup import rebuild


RTLD = BASE["rtld"]
SDK = BASE["sdk"]
ARGS = tuple(getattr(registers, f"UC_ARM64_REG_X{i}") for i in range(30))
STACK = 0x10010000
DATA = 0x10020000
STOP = RTLD + 0xe000
EXCEPTION_HANDLER = BASE["sdk"] + 0x14a5b8


@unittest.skipUnless(importlib.util.find_spec("ziglang") and (ROOT / "build/index.sqlite").is_file(),
                     "requires ziglang and the ExeFS index")
class StartupTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        temp = tempfile.TemporaryDirectory()
        cls.addClassCleanup(temp.cleanup)
        cls.out = Path(temp.name)
        cls.image = Image(ROOT / "ExeFS", "rtld")
        selectors = ("rtld:0x0", "rtld:0x2010", "rtld:0x1a40", "rtld:0x1730", "rtld:0x1740", "rtld:0x1750",
                     "sdk:0x110dd0", "main:0x10", "sdk:0x149654", "sdk:0x1505b0", "sdk:0x1374d4",
                     "sdk:0x144df8", "sdk:0x144948", "sdk:0x1497fc", "sdk:0x14a230", "sdk:0x14a4b0",
                     "sdk:0x56b220", "sdk:0x1451a0", "sdk:0x1453c0", "sdk:0x1468f0",
                     "sdk:0x86920", "sdk:0x86738", "sdk:0x113180", "sdk:0x113380", "sdk:0x113440",
                     "sdk:0x1357d4", "sdk:0x3712f4", "sdk:0x130680", "sdk:0x135ad0", "sdk:0x127c60",
                     "sdk:0x145ce0", "sdk:0x146430", "sdk:0x1465c0")
        uri = (ROOT / "build/index.sqlite").as_uri() + "?mode=ro"
        with closing(sqlite3.connect(uri, uri=True)) as db:
            cls.reports = rebuild(db, ROOT / "ExeFS", cls.out, selectors, ("O1", "O2", "Os"))

    def cpu(self, rva, compiled):
        uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
        uc.mem_map(RTLD, 0x10000)
        uc.mem_write(RTLD, bytes(self.image.nso.image))
        uc.mem_map(STACK - 0x10000, 0x10000)
        uc.reg_write(registers.UC_ARM64_REG_SP, STACK)
        uc.reg_write(registers.UC_ARM64_REG_LR, STOP)
        if compiled:
            with (self.out / "rtld" / f"{rva:x}" / "rebuilt.elf").open("rb") as file:
                elf = ELFFile(file)
                for name in (".text", ".rodata", ".got"):
                    section = elf.get_section_by_name(name)
                    if section is not None:
                        uc.mem_write(section["sh_addr"], section.data())
        return uc

    def entry_trace(self, compiled, exception, ready, slot):
        uc = self.cpu(0, compiled)
        page = EXCEPTION_HANDLER & ~0xfff
        uc.mem_map(page, 0x1000)
        uc.mem_write(RTLD + 0x5000, struct.pack("<I", ready))
        uc.mem_write(RTLD + 0x41d0, struct.pack("<Q", slot))
        uc.mem_write(RTLD + 0x5010, b"\xff" * 0x108)
        for i, reg in enumerate(ARGS):
            uc.reg_write(reg, 0x1000 + i)
        uc.reg_write(ARGS[0], exception)
        uc.reg_write(ARGS[1], 0xfedcba9800000066)

        seen = []
        helpers = {
            RTLD + 0x2010: ("fill_bytes", 3, None),
            RTLD + 0x1a40: ("apply_loader_self_relocations", 2, None),
            RTLD + 0x100: ("initialize_module_loader", 2, None),
            RTLD + 0x1730: ("get_early_sdk_callback", 0, RTLD + 0x1a18),
            RTLD + 0x1740: ("get_module_init_callback", 0, RTLD + 0x1670),
            RTLD + 0x1750: ("get_module_fini_callback", 0, RTLD + 0x16e0),
        }

        def hook(cpu, address, size, user_data):
            if address in helpers:
                name, count, result = helpers[address]
                values = tuple(cpu.reg_read(reg) for reg in ARGS[:count])
                seen.append((name, values))
                if name == "fill_bytes":
                    dest, byte, n = values
                    cpu.mem_write(dest, bytes([byte]) * n)
                if result is not None:
                    cpu.reg_write(ARGS[0], result)
                cpu.reg_write(registers.UC_ARM64_REG_PC, cpu.reg_read(registers.UC_ARM64_REG_LR))
            elif address == RTLD + 0x2530:
                seen.append(("sdk_start", tuple(cpu.reg_read(reg) for reg in ARGS[:5])))
                cpu.emu_stop()
            elif address == RTLD + 0x1ff0:
                seen.append(("svc_return_from_exception", (cpu.reg_read(ARGS[0]),)))
                cpu.emu_stop()
            elif address == EXCEPTION_HANDLER:
                seen.append(("exception_handler", tuple(cpu.reg_read(reg) for reg in ARGS),
                             cpu.reg_read(registers.UC_ARM64_REG_SP)))
                cpu.emu_stop()

        uc.hook_add(UC_HOOK_CODE, hook)
        uc.emu_start(RTLD, STOP, count=1000)
        return seen, bytes(uc.mem_read(RTLD + 0x5010, 0x108))

    def test_entry_boot_and_exception_transfers(self):
        original = self.entry_trace(False, 0, 0, 0)
        self.assertEqual(original, self.entry_trace(True, 0, 0, 0))
        self.assertEqual(original[0][0], ("fill_bytes", (RTLD + 0x5010, 0, 0x108)))
        self.assertEqual(original[0][-1],
                         ("sdk_start", (0x66, RTLD + 0x6000, RTLD + 0x1a18, RTLD + 0x1670, RTLD + 0x16e0)))
        self.assertEqual(original[1], bytes(0x108))
        for ready, slot in ((0, EXCEPTION_HANDLER), (1, 0), (1, EXCEPTION_HANDLER)):
            with self.subTest(ready=ready, slot=slot):
                trace, _ = original = self.entry_trace(False, 3, ready, slot)
                self.assertEqual(original, self.entry_trace(True, 3, ready, slot))
                if ready and slot:
                    self.assertEqual(trace[0][0], "exception_handler")
                    self.assertEqual(trace[0][1][:2], (3, 0xfedcba9800000066))
                    self.assertEqual(trace[0][2], STACK)
                else:
                    self.assertEqual(trace, [("svc_return_from_exception", (0xf801,))])

    def test_callback_getters_are_exact(self):
        getters = {"rtld+0x1730", "rtld+0x1740", "rtld+0x1750"}
        for report in self.reports:
            if report["function"] in getters:
                self.assertTrue(any(c["exact"] for c in report["candidates"]), report["function"])

    def test_sdk_handoff_is_exact(self):
        report = next(report for report in self.reports if report["function"] == "sdk+0x110dd0")
        self.assertTrue(any(c["exact"] for c in report["candidates"]))

    def test_module_init_keeps_stack_arguments_and_constructor_order(self):
        folder = self.out / "main" / "10"
        base = BASE["main"]
        slots = base + 0x3449348
        state = base + 0x344f000
        init_dso = base + 0x2833e00
        protect_relro = base + 0x2833e10
        dso_args = tuple(DATA + 16 * i for i in range(21))
        permutation = (10, 11, 12, 13, 14, 15, 17, 18, 20, 19, 9, 16, 8, 7, 6, 5, 4, 3, 2, 1, 0)
        relro_args = tuple(DATA + 16 * i for i in range(21, 26))
        constructors = (DATA + 0x200, DATA + 0x210)

        def trace(path, initial, result):
            uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
            for page in (base, slots & ~0xfff, state, init_dso & ~0xfff, DATA, STACK - 0x1000):
                uc.mem_map(page, 0x1000)
            uc.mem_write(base + 0x10, path.read_bytes())
            uc.mem_write(slots, struct.pack("<21Q", *dso_args))
            uc.mem_write(base + 0x34493f0, struct.pack("<7Q", *relro_args, DATA + 16, DATA))
            uc.mem_write(state, struct.pack("<I", initial))
            uc.mem_write(DATA, struct.pack("<2Q", *constructors))
            uc.reg_write(registers.UC_ARM64_REG_SP, STACK)
            uc.reg_write(registers.UC_ARM64_REG_LR, base + 0xff0)
            seen = []

            def on_call(cpu, address, size, user_data):
                if address == init_dso:
                    sp = cpu.reg_read(registers.UC_ARM64_REG_SP)
                    stack_args = struct.unpack("<13Q", cpu.mem_read(sp, 13 * 8))
                    seen.append((address, tuple(cpu.reg_read(reg) for reg in ARGS[:8]) + stack_args))
                    cpu.reg_write(ARGS[0], result)
                elif address == protect_relro:
                    seen.append((address, tuple(cpu.reg_read(reg) for reg in ARGS[:5])))
                elif address in constructors:
                    seen.append(address)
                else:
                    return
                cpu.reg_write(registers.UC_ARM64_REG_PC, cpu.reg_read(registers.UC_ARM64_REG_LR))

            uc.hook_add(UC_HOOK_CODE, on_call)
            uc.emu_start(base + 0x10, base + 0xff0, count=1000)
            self.assertEqual(uc.reg_read(registers.UC_ARM64_REG_PC), base + 0xff0)
            return seen, struct.unpack("<I", uc.mem_read(state, 4))[0]

        libc = (init_dso, tuple(dso_args[i] for i in permutation))
        setup = [(protect_relro, relro_args), *constructors]
        for initial, result, expected in ((0, 2, [libc, *setup]), (0, 1, [libc]), (2, 0, setup)):
            with self.subTest(initial=initial, result=result):
                for filename in ("original.bin", "rebuilt.bin"):
                    self.assertEqual(trace(folder / filename, initial, result), (expected, initial or result))

    def test_fill_bytes_at_all_alignments(self):
        data = bytes((i * 23) % 256 for i in range(512))
        for compiled in (False, True):
            uc = self.cpu(0x2010, compiled)
            uc.mem_map(DATA, 0x1000)
            for offset in range(8):
                for size in (0, 1, 2, 3, 6, 7, 8, 9, 24, 25, 31, 32, 64, 65, 127, 128, 255):
                    with self.subTest(compiled=compiled, offset=offset, size=size):
                        uc.mem_write(DATA, data)
                        for reg, value in zip(ARGS, (DATA + offset, 0x1a5, size)):
                            uc.reg_write(reg, value)
                        uc.emu_start(RTLD + 0x2010, STOP, count=1000)
                        self.assertEqual(uc.reg_read(ARGS[0]), DATA + offset)
                        self.assertEqual(bytes(uc.mem_read(DATA, len(data))),
                                         data[:offset] + b"\xa5" * size + data[offset + size:])

    def sdk_cpu(self, rva, filename, mapped_addresses):
        uc = Uc(UC_ARCH_ARM64, UC_MODE_ARM)
        entry = SDK + rva
        folder = self.out / "sdk" / f"{rva:x}"
        if filename == "rebuilt.bin":
            # The linked candidate can include helpers and tables outside the function extent.
            with (folder / "rebuilt.elf").open("rb") as file:
                elf = ELFFile(file)
                sections = [elf.get_section_by_name(name) for name in (".text", ".rodata", ".got")]
                segments = [(s["sh_addr"], s.data()) for s in sections if s is not None and s["sh_size"]]
        else:
            segments = [(entry, (folder / filename).read_bytes())]
        pages = {DATA, STACK - 0x1000}
        for start, content in segments:
            pages.update(range(start & ~0xfff, (start + len(content) + 0xfff) & ~0xfff, 0x1000))
        pages.update(addr & ~0xfff for addr in mapped_addresses)
        for page in pages:
            uc.mem_map(page, 0x1000)
        for start, content in segments:
            uc.mem_write(start, content)
        uc.reg_write(registers.UC_ARM64_REG_SP, STACK)
        uc.reg_write(registers.UC_ARM64_REG_LR, STOP)
        return uc

    def test_process_region_queries_and_error_result(self):
        query, abort = SDK + 0x17566c, SDK + 0x6464d0
        ids = (4, 5, 2, 3, 12, 13)
        handle = 0xffff8001
        sentinel = 0xcccccccccccccccc
        values = {info: 0x200000 * (i + 1) for i, info in enumerate(ids)}
        for fail_at in (None, 2):
            for filename in ("original.bin", "rebuilt.bin"):
                with self.subTest(fail_at=fail_at, filename=filename):
                    uc = self.sdk_cpu(0x149654, filename, (query, abort))
                    uc.mem_write(DATA, struct.pack("<6Q", *(sentinel,) * 6))
                    for reg, value in zip(ARGS, (DATA, handle)):
                        uc.reg_write(reg, value)
                    seen = []

                    def on_call(cpu, address, size, user_data):
                        if address == query:
                            out, info, process, sub_id = (cpu.reg_read(reg) for reg in ARGS[:4])
                            seen.append((info, process, sub_id))
                            cpu.mem_write(out, struct.pack("<Q", values[info]))
                            cpu.reg_write(ARGS[0], 0x1234 if info == fail_at else 0)
                            cpu.reg_write(registers.UC_ARM64_REG_PC, cpu.reg_read(registers.UC_ARM64_REG_LR))
                        elif address == abort:
                            seen.append(struct.unpack("<I", cpu.mem_read(cpu.reg_read(ARGS[0]), 4))[0])
                            cpu.emu_stop()

                    uc.hook_add(UC_HOOK_CODE, on_call)
                    uc.emu_start(SDK + 0x149654, STOP, count=1000)
                    count = len(ids) if fail_at is None else ids.index(fail_at)
                    expected = [(info, handle, 0) for info in ids[:count]]
                    if fail_at is not None:
                        expected.extend(((fail_at, handle, 0), 0x1234))
                    self.assertEqual(seen, expected)
                    self.assertEqual(struct.unpack("<6Q", uc.mem_read(DATA, 48)),
                                     tuple(values[info] for info in ids[:count]) + (sentinel,) * (6 - count))

    def test_relro_permission_calls_for_module_flags(self):
        permission, attribute = SDK + 0x1754bc, SDK + 0x1754c4
        got = SDK + 0xb66e20
        head, module, other = DATA + 0x20, DATA + 0x100, DATA + 0x200
        start, lazy_end, end = 0x12000000, 0x12002000, 0x12005000
        read_only = (permission, start, 0x2000, 1)
        lock_first = (attribute, start, 0x2000, 0x10, 0x10)
        lock_all = (attribute, start, 0x5000, 0x10, 0x10)
        lock_last = (attribute, lazy_end, 0x3000, 0x10, 0x10)
        cases = [
            (0, False, 0, [read_only, lock_first, lock_last]),
            (0, False, 1, [read_only, lock_first]),
            (4, False, 2, [(permission, start, 0x5000, 1), lock_all]),
            (8, False, 2, [lock_all]),
            (8, False, 1, []),
            (0, True, 2, []),
        ]
        for flags, auxiliary, modules, expected in cases:
            for filename in ("original.bin", "rebuilt.bin"):
                with self.subTest(flags=flags, auxiliary=auxiliary, modules=modules, filename=filename):
                    uc = self.sdk_cpu(0x1505b0, filename, (permission, attribute, got))
                    uc.mem_write(got, struct.pack("<Q", DATA))
                    uc.mem_write(DATA, struct.pack("<Q", head if modules else 0))
                    uc.mem_write(head + 8, struct.pack("<Q", module))
                    uc.mem_write(module + 8, struct.pack("<Q", other if modules == 2 else head))
                    uc.mem_write(other + 8, struct.pack("<Q", head))
                    uc.mem_write(module + 0x20, struct.pack("<Q", DATA if auxiliary else 0))
                    uc.mem_write(module + 0xc3, bytes([flags]))
                    for reg, value in zip(ARGS, (start, lazy_end, end, module)):
                        uc.reg_write(reg, value)
                    seen = []

                    def on_call(cpu, address, size, user_data):
                        if address in (permission, attribute):
                            count = 3 if address == permission else 4
                            seen.append((address, *(cpu.reg_read(reg) for reg in ARGS[:count])))
                            cpu.reg_write(ARGS[0], 0)
                            cpu.reg_write(registers.UC_ARM64_REG_PC, cpu.reg_read(registers.UC_ARM64_REG_LR))

                    uc.hook_add(UC_HOOK_CODE, on_call)
                    uc.emu_start(SDK + 0x1505b0, STOP, count=1000)
                    self.assertEqual(uc.reg_read(registers.UC_ARM64_REG_PC), STOP)
                    self.assertEqual(seen, expected)

    def test_standard_allocator_handoff_rounds_the_heap(self):
        init_heap, allocate_tls = SDK + 0x64a630, SDK + 0x646860
        unaligned = 0x14000111
        seen_expected = [(init_heap, DATA + 0x18, 0x14001000, 0x8000, 0),
                         (allocate_tls, DATA + 0x10, SDK + 0x1375a0)]
        for filename in ("original.bin", "rebuilt.bin"):
            with self.subTest(filename=filename):
                uc = self.sdk_cpu(0x1374d4, filename, (init_heap, allocate_tls))
                for reg, value in zip(ARGS, (DATA, unaligned, 0x8fff, 1)):
                    uc.reg_write(reg, value)
                seen = []

                def on_call(cpu, address, size, user_data):
                    if address in (init_heap, allocate_tls):
                        count = 4 if address == init_heap else 2
                        seen.append((address, *(cpu.reg_read(reg) for reg in ARGS[:count])))
                        if address == allocate_tls:
                            cpu.mem_write(cpu.reg_read(ARGS[0]), struct.pack("<I", 9))
                        cpu.reg_write(ARGS[0], 0)
                        cpu.reg_write(registers.UC_ARM64_REG_PC, cpu.reg_read(registers.UC_ARM64_REG_LR))

                uc.hook_add(UC_HOOK_CODE, on_call)
                uc.emu_start(SDK + 0x1374d4, STOP, count=1000)
                self.assertEqual(uc.reg_read(registers.UC_ARM64_REG_PC), STOP)
                self.assertEqual(seen, seen_expected)
                self.assertEqual(bytes(uc.mem_read(DATA, 2)), b"\x01\x01")
                self.assertEqual(struct.unpack("<I", uc.mem_read(DATA + 0x10, 4))[0], 9)

    def test_tls_slot_selection_respects_application_limit_and_sdk_range(self):
        enter, leave, search, clear = (SDK + rva for rva in (0x64a810, 0x64a830, 0x64b5c0, 0x64b1f0))
        manager_slot, noop = SDK + 0xb66d70, SDK + 0x144ee0
        tls, thread, output, manager = DATA + 0x200, DATA + 0x400, DATA + 0x600, DATA + 0x800
        thread_lock, table_lock = thread + 0x1a8, DATA + 0x108
        callback = DATA + 0x700
        locks = [(enter, thread_lock), (enter, table_lock), (leave, table_lock), (leave, thread_lock)]

        cases = [(False, 1, callback, 1), (False, 16, callback, None), (True, 16, 0, 30)]
        for sdk_slot, used, destructor, index in cases:
            for filename in ("original.bin", "rebuilt.bin"):
                with self.subTest(sdk_slot=sdk_slot, used=used, filename=filename):
                    uc = self.sdk_cpu(0x144df8, filename, (enter, leave, search, clear, manager_slot))
                    path = self.out / "sdk" / "144948" / filename
                    uc.mem_write(SDK + 0x144948, path.read_bytes())
                    uc.mem_write(manager_slot, struct.pack("<Q", manager))
                    uc.mem_write(tls + 0x1f8, struct.pack("<Q", thread))
                    uc.mem_write(DATA, struct.pack("<iI32Q", used, 0, callback, *([0] * 30), callback))
                    uc.mem_write(output, struct.pack("<I", 0xfeed))
                    uc.reg_write(registers.UC_ARM64_REG_TPIDRRO_EL0, tls)
                    for reg, value in zip(ARGS, (DATA, output, destructor, sdk_slot)):
                        uc.reg_write(reg, value)
                    seen = []

                    def on_call(cpu, address, size, user_data):
                        if address == search:
                            cpu.reg_write(registers.UC_ARM64_REG_PC, SDK + 0x144948)
                        elif address in (enter, leave, clear):
                            count = 2 if address == clear else 1
                            seen.append((address, *(cpu.reg_read(reg) for reg in ARGS[:count])))
                            cpu.reg_write(registers.UC_ARM64_REG_PC, cpu.reg_read(registers.UC_ARM64_REG_LR))

                    uc.hook_add(UC_HOOK_CODE, on_call)
                    uc.emu_start(SDK + 0x144df8, STOP, count=1000)
                    self.assertEqual(uc.reg_read(registers.UC_ARM64_REG_PC), STOP)
                    self.assertEqual(uc.reg_read(ARGS[0]), int(index is not None))
                    count, = struct.unpack("<i", uc.mem_read(DATA, 4))
                    actual, = struct.unpack("<I", uc.mem_read(output, 4))
                    if index is None:
                        self.assertEqual((actual, count, seen), (0xfeed, used, locks))
                    else:
                        self.assertEqual((actual, count), (index, used + int(not sdk_slot)))
                        self.assertEqual(seen, [*locks, (clear, manager + 0xf0, index)])
                        pointer, = struct.unpack("<Q", uc.mem_read(DATA + 8 + 8 * index, 8))
                        self.assertEqual(pointer, destructor or noop)

    def test_writer_lock_waits_for_readers_and_signals_the_next_writer(self):
        arbitrate, unlock, wait, signal, broadcast = (
            SDK + rva for rva in (0x1755e4, 0x1755ec, 0x64a820, 0x64a860, 0x64a840))
        tls, thread = DATA + 0x200, DATA + 0x500
        handle, other, waiters = 0x1234, 0x5678, 1 << 30
        writer_active, writer_waiting, readers = 1 << 62, 1 << 52, 3 << 32

        cases = [
            (0x1497fc, 0, 0, 0, handle, 0, 0, []),
            (0x1497fc, other, 0, 0, handle, 0, 0, [(arbitrate, other, DATA, handle)]),
            (0x14a230, readers, 0, 0, writer_active | handle, thread, 1, [(wait, DATA + 0x28, DATA)]),
            (0x14a230, writer_active | handle, thread, 1, writer_active | handle, thread, 2, []),
            (0x14a4b0, writer_active | handle, thread, 2, writer_active | handle, thread, 1, []),
            (0x14a4b0, writer_active | writer_waiting | waiters | handle, thread, 1,
             writer_waiting, 0, 0, [(signal, DATA + 0x28), (unlock, DATA)]),
            (0x14a4b0, writer_active | (1 << 42) | handle, thread, 1,
             1 << 42, 0, 0, [(broadcast, DATA + 0x24)]),
        ]
        for rva, state, writer, depth, expected_state, expected_writer, expected_depth, expected_calls in cases:
            for filename in ("original.bin", "rebuilt.bin"):
                with self.subTest(rva=hex(rva), state=hex(state), depth=depth, filename=filename):
                    uc = self.sdk_cpu(rva, filename, (arbitrate, unlock, wait, signal, broadcast))
                    uc.mem_write(tls + 0x1f8, struct.pack("<Q", thread))
                    uc.mem_write(thread + 0x1b0, struct.pack("<I", handle))
                    uc.mem_write(DATA, struct.pack("<Q16xQI", state, writer, depth))
                    uc.reg_write(registers.UC_ARM64_REG_TPIDRRO_EL0, tls)
                    uc.reg_write(ARGS[0], DATA)
                    seen = []
                    arg_counts = {arbitrate: 3, unlock: 1, wait: 2, signal: 1, broadcast: 1}

                    def on_call(cpu, address, size, user_data):
                        if address not in arg_counts:
                            return
                        seen.append((address, *(cpu.reg_read(reg) for reg in ARGS[:arg_counts[address]])))
                        word, = struct.unpack("<Q", cpu.mem_read(DATA, 8))
                        if address == wait:
                            self.assertEqual(word, readers | writer_waiting | handle)
                            cpu.mem_write(DATA, struct.pack("<Q", word & ~readers))
                        elif address == arbitrate:
                            self.assertEqual(word, other | waiters)
                            cpu.mem_write(DATA, struct.pack("<Q", handle))
                        elif address == unlock:
                            self.assertEqual(word, writer_waiting | waiters | handle)
                            cpu.mem_write(DATA, struct.pack("<Q", word & ~0xffffffff))
                        cpu.reg_write(ARGS[0], 0)
                        cpu.reg_write(registers.UC_ARM64_REG_PC, cpu.reg_read(registers.UC_ARM64_REG_LR))

                    uc.hook_add(UC_HOOK_CODE, on_call)
                    uc.emu_start(SDK + rva, STOP, count=1000)
                    self.assertEqual(uc.reg_read(registers.UC_ARM64_REG_PC), STOP)
                    actual = struct.unpack("<Q16xQI", uc.mem_read(DATA, 0x24))
                    self.assertEqual(actual, (expected_state, expected_writer, expected_depth))
                    self.assertEqual(seen, expected_calls)

    def test_quick_exit_drains_callbacks_with_registration_unlocked(self):
        lock, unlock, registry = (SDK + rva for rva in (0x56ed80, 0x56ed90, 0xc49d30))
        first, second, added = DATA + 0x100, DATA + 0x104, DATA + 0x108
        for filename in ("original.bin", "rebuilt.bin"):
            with self.subTest(filename=filename):
                uc = self.sdk_cpu(0x56b220, filename, (lock, unlock, registry))
                uc.mem_write(registry, struct.pack("<iI2Q", 2, 0, first, second))
                seen = []
                held = False

                def on_call(cpu, address, size, user_data):
                    nonlocal held
                    if address in (lock, unlock):
                        self.assertEqual(cpu.reg_read(ARGS[0]), registry + 4)
                        self.assertEqual(held, address == unlock)
                        held = address == lock
                    elif address in (first, second, added):
                        self.assertFalse(held)
                        if address == second:
                            cpu.mem_write(registry, struct.pack("<iI2Q", 2, 0, first, added))
                    else:
                        return
                    seen.append(address)
                    cpu.reg_write(registers.UC_ARM64_REG_PC, cpu.reg_read(registers.UC_ARM64_REG_LR))

                uc.hook_add(UC_HOOK_CODE, on_call)
                uc.emu_start(SDK + 0x56b220, STOP, count=1000)
                self.assertEqual(uc.reg_read(registers.UC_ARM64_REG_PC), STOP)
                self.assertEqual(seen, [lock, unlock, second, lock, unlock, added, lock, unlock, first, lock])
                self.assertTrue(held)
                self.assertEqual(bytes(uc.mem_read(registry, 4)), bytes(4))

    def test_process_heap_uses_best_fit_and_coalesces_growth(self):
        current, enter, leave, resize = (SDK + rva for rva in (0x647700, 0x64a810, 0x64a830, 0x64b5e0))
        heap, thread, output, head = DATA + 0x1000, DATA + 0x200, DATA + 0x100, DATA + 0x18
        locks = [(enter, thread + 0x1a8), (enter, DATA + 0x28),
                 (leave, DATA + 0x28), (leave, thread + 0x1a8)]

        def run(rva, filename, free, size, request, kernel_result):
            uc = self.sdk_cpu(rva, filename, (current, enter, leave, resize))
            uc.mem_map(heap, 0x8000)
            uc.mem_write(heap, b"\x91" * 0x8000)
            blocks = [heap + offset for offset, _ in free]
            uc.mem_write(DATA, struct.pack("<5Q", heap, size, 0x1000, blocks[-1], blocks[0]))
            for prev, address, nxt, (_, length) in zip([head, *blocks], blocks, [*blocks[1:], head], free):
                uc.mem_write(address, struct.pack("<3Q", prev, nxt, length))
            uc.mem_write(output, struct.pack("<Q", 0xca11))
            allocate = rva == 0x1453c0
            args = (DATA, output, request) if allocate else (DATA, request)
            for reg, value in zip(ARGS, args):
                uc.reg_write(reg, value)
            calls = []

            def on_call(cpu, address, size, user_data):
                if address == current:
                    cpu.reg_write(ARGS[0], thread)
                elif address in (enter, leave):
                    calls.append((address, cpu.reg_read(ARGS[0])))
                elif address == resize:
                    implementation, base_out, requested = (cpu.reg_read(reg) for reg in ARGS[:3])
                    calls.append((address, implementation, requested))
                    cpu.mem_write(base_out, struct.pack("<Q", heap if not kernel_result else 0))
                    cpu.reg_write(ARGS[0], kernel_result)
                else:
                    return
                cpu.reg_write(registers.UC_ARM64_REG_PC, cpu.reg_read(registers.UC_ARM64_REG_LR))

            uc.hook_add(UC_HOOK_CODE, on_call)
            uc.emu_start(SDK + rva, STOP, count=2000)
            self.assertEqual(uc.reg_read(registers.UC_ARM64_REG_PC), STOP)
            return uc.reg_read(ARGS[0]), calls, bytes(uc.mem_read(DATA, 0x108)), bytes(uc.mem_read(heap, 0x8000))

        ranges = [(0, 0x2000), (0x3000, 0x1000)]
        cases = [
            (0x1451a0, ranges, 0x4000, 0x5000, 0, 0, True),
            (0x1451a0, ranges, 0x4000, 0x5000, 0x1003, 0x1003, True),
            (0x1451a0, ranges, 0x4000, 0x3000, 0, 0, True),
            (0x1451a0, ranges, 0x4000, 0x2000, 0, 0x803, False),
            (0x1453c0, [(0, 0x3000), (0x5000, 0x2000)], 0x7000, 0x1000, 0, 0, False),
            (0x1453c0, ranges, 0x4000, 0x3000, 0, 0x1003, False),
        ]
        for rva, free, size, request, kernel_result, status, calls_kernel in cases:
            with self.subTest(rva=hex(rva), request=hex(request), kernel_result=hex(kernel_result)):
                original = run(rva, "original.bin", free, size, request, kernel_result)
                self.assertEqual(run(rva, "rebuilt.bin", free, size, request, kernel_result), original)
                result, calls, state, memory = original
                self.assertEqual(result, status)
                expected_calls = [*locks[:2], (resize, DATA + 0x2c, request), *locks[2:]] if calls_kernel else locks
                self.assertEqual(calls, expected_calls)
                if rva == 0x1453c0 and status == 0:
                    self.assertEqual(struct.unpack_from("<Q", state, 0x100)[0], heap + 0x5000)
                    self.assertEqual(struct.unpack_from("<Q", memory, 0x6010)[0], 0x1000)
                elif rva == 0x1451a0 and request == 0x5000 and status == 0:
                    self.assertEqual(struct.unpack_from("<Q", memory, 0x3010)[0], 0x2000)
                    self.assertEqual(memory[0x4000:0x4018], bytes(0x18))

    def test_vamm_range_insertion_matches_rotations_and_duplicates(self):
        keys = (60, 30, 50, 40, 90, 70, 10, 20, 80, 100, 85, 58, 57, 59, 50)
        entry, nodes = SDK + 0x1468f0, DATA + 0x100

        def trace(filename):
            uc = self.sdk_cpu(0x1468f0, filename, ())
            snapshots = []
            for i, key in enumerate(keys):
                node = nodes + i * 0x30
                uc.mem_write(node, struct.pack("<6Q", 0, 0, 0, 0x7c00000000, key << 12, 0x1000))
                uc.reg_write(ARGS[0], DATA)
                uc.reg_write(ARGS[1], node)
                uc.reg_write(registers.UC_ARM64_REG_LR, STOP)
                uc.emu_start(entry, STOP, count=1000)
                self.assertEqual(uc.reg_read(registers.UC_ARM64_REG_PC), STOP)
                snapshots.append(bytes(uc.mem_read(DATA, 0x100 + len(keys) * 0x30)))
            return snapshots

        original = trace("original.bin")
        self.assertEqual(trace("rebuilt.bin"), original)
        self.assertEqual(original[-1][:-0x30], original[-2][:-0x30])

    def test_tinymt_seed_mixing_and_zero_state_repair(self):
        finalize = SDK + 0x6460a0

        def run(rva, filename, words, initial):
            uc = self.sdk_cpu(rva, filename, (finalize,))
            seed = DATA + 0x100
            uc.mem_write(DATA, struct.pack("<4I", *initial))
            if words:
                values = [(0xdeadbeef * (i + 1)) & 0xffffffff for i in range(words)]
                uc.mem_write(seed, struct.pack(f"<{words}I", *values))
            for reg, value in zip(ARGS, (DATA, seed if words else 0, words)):
                uc.reg_write(reg, value)

            def on_call(cpu, address, size, user_data):
                if address == finalize:
                    self.assertEqual(cpu.reg_read(ARGS[0]), DATA)
                    cpu.reg_write(registers.UC_ARM64_REG_PC, cpu.reg_read(registers.UC_ARM64_REG_LR))

            uc.hook_add(UC_HOOK_CODE, on_call)
            uc.emu_start(SDK + rva, STOP, count=10000)
            self.assertEqual(uc.reg_read(registers.UC_ARM64_REG_PC), STOP)
            return bytes(uc.mem_read(DATA, 16))

        cases = [(0x86920, words, (0, 0, 0, 0)) for words in (0, 1, 4, 7, 8, 17)]
        cases += [(0x86738, 0, state) for state in ((0, 0, 0, 0), (0x80000000, 0, 0, 0), (1, 2, 3, 4))]
        for rva, words, state in cases:
            with self.subTest(rva=hex(rva), words=words, state=state):
                original = run(rva, "original.bin", words, state)
                self.assertEqual(run(rva, "rebuilt.bin", words, state), original)
                self.assertNotEqual(original, bytes(16))

    def test_unit_heap_aligns_and_extends_its_free_chain(self):
        init = SDK + 0x649b80
        header, start, end = DATA + 0xa00, DATA + 0x120, DATA + 0x200

        def trace(filename):
            page = b"\xa5" * 0x1000
            calls = [(0x113180, (DATA + 0x103, 0x110, 0x18, 0x20, 4, 0, header)),
                     (0x113440, (header,)), (0x113380, (header, 0x60))]
            snapshots = []
            for rva, args in calls:
                uc = self.sdk_cpu(rva, filename, (init,))
                uc.mem_write(DATA, page)
                for reg, value in zip(ARGS, args):
                    uc.reg_write(reg, value)

                def on_call(cpu, address, size, user_data):
                    if address == init:
                        ptr, magic, begin, limit, options = (cpu.reg_read(reg) for reg in ARGS[:5])
                        self.assertEqual((ptr, magic, begin, limit, options), (header, 0x554e5448, start, end, 4))
                        cpu.mem_write(ptr, struct.pack("<I", magic))
                        cpu.mem_write(ptr + 0x30, struct.pack("<QQ", begin, limit))
                        cpu.mem_write(ptr + 0x60, bytes([options]))
                        cpu.reg_write(registers.UC_ARM64_REG_PC, cpu.reg_read(registers.UC_ARM64_REG_LR))

                uc.hook_add(UC_HOOK_CODE, on_call)
                uc.emu_start(SDK + rva, STOP, count=1000)
                self.assertEqual(uc.reg_read(registers.UC_ARM64_REG_PC), STOP)
                if rva != 0x113380:
                    returned = header if rva == 0x113180 else start
                    self.assertEqual(uc.reg_read(ARGS[0]), returned)
                page = bytes(uc.mem_read(DATA, 0x1000))
                snapshots.append(page)
            return snapshots

        original = trace("original.bin")
        self.assertEqual(trace("rebuilt.bin"), original)
        page = original[-1]
        self.assertEqual(struct.unpack_from("<Q", page, 0xa38)[0], end + 0x60)
        self.assertEqual(struct.unpack_from("<QQII", page, 0xa68), (start + 0x20, 0x20, 0x20, 1))
        for offset in range(0x140, 0x240, 0x20):
            self.assertEqual(struct.unpack_from("<Q", page, offset)[0], DATA + offset + 0x20)
        self.assertEqual(struct.unpack_from("<Q", page, 0x240)[0], 0)

    def test_central_heap_chooses_backing_and_preserves_failure_path(self):
        reserve, free, physical, construct, initialize, destroy = (
            SDK + rva for rva in (0x64a070, 0x64a0c0, 0x64a0f0, 0x64a610, 0x64a560, 0x64a620))
        first, second = 0x18000008, 0x18008008
        backing, options = 0x18001003, 8
        supplied_calls = [(construct, 0x18002000), (initialize, 0x18002000, 0x18002000, 0x1000, 0, 1)]
        virtual_calls = [(reserve, 0x2000), (free, first, 0x2000), (reserve, 0x3000),
                         (physical, 0x18009000, 0xa40, 3), (construct, 0x18009000),
                         (initialize, 0x18009000, 0x18009000, 0x3000, 1, 1)]
        cases = [
            (backing, 0, supplied_calls, (0x18002000, 0, options, 0x18002000, 0x18003000)),
            (0, 0, virtual_calls, (0x18009000, 1, options, second, second + 0x3000)),
            (backing, 12, [*supplied_calls, (destroy, 0x18002000)],
             (0x18002000, 0x5a, options, 0x18002000, 0x18003000)),
        ]
        for memory, result, expected_calls, layout in cases:
            for filename in ("original.bin", "rebuilt.bin"):
                with self.subTest(memory=hex(memory), result=result, filename=filename):
                    uc = self.sdk_cpu(0x1357d4, filename, (reserve, free, physical, construct, initialize, destroy))
                    uc.mem_write(DATA + 8, b"\x5a")
                    for reg, value in zip(ARGS, (DATA, memory, 0x2000, options)):
                        uc.reg_write(reg, value)
                    calls = []
                    virtual_regions = iter((first, second))
                    arg_counts = {free: 2, physical: 3, construct: 1, initialize: 5, destroy: 1}

                    def on_call(cpu, address, size, user_data):
                        if address == reserve:
                            calls.append((address, cpu.reg_read(ARGS[1])))
                            cpu.mem_write(cpu.reg_read(ARGS[0]), struct.pack("<Q", next(virtual_regions)))
                        elif address in arg_counts:
                            calls.append((address, *(cpu.reg_read(reg) for reg in ARGS[:arg_counts[address]])))
                        else:
                            return
                        cpu.reg_write(ARGS[0], result if address == initialize else 0)
                        cpu.reg_write(registers.UC_ARM64_REG_PC, cpu.reg_read(registers.UC_ARM64_REG_LR))

                    uc.hook_add(UC_HOOK_CODE, on_call)
                    uc.emu_start(SDK + 0x1357d4, STOP, count=2000)
                    self.assertEqual(uc.reg_read(registers.UC_ARM64_REG_PC), STOP)
                    self.assertEqual(uc.reg_read(ARGS[0]), result)
                    self.assertEqual(calls, expected_calls)
                    self.assertEqual(struct.unpack("<QB3xIQQ", uc.mem_read(DATA, 0x20)), layout)

    def test_error_context_work_buffer_matches_heap_and_series_layout(self):
        memset, unit, exp, attach, slots = (SDK + rva for rva in (0x643a10, 0x649a70, 0x647150, 0x655550, 0xb67e68))
        buffer = DATA + 0x1000
        counts = {memset: 3, unit: 6, exp: 3, attach: 2}

        def run(filename):
            uc = self.sdk_cpu(0x3712f4, filename, (memset, unit, exp, attach, slots))
            uc.mem_map(buffer, 0xb000)
            uc.mem_write(buffer, b"\x7f" * 0xb000)
            uc.mem_write(slots, struct.pack("<3Q", 0x18000000, 0x18001000, 0x18002000))
            uc.reg_write(ARGS[0], buffer)
            calls = []

            def on_call(cpu, address, size, user_data):
                if address not in counts:
                    return
                args = tuple(cpu.reg_read(reg) for reg in ARGS[:counts[address]])
                if address == attach:
                    args = (args[0], *struct.unpack("<4Q", cpu.mem_read(args[1], 32)))
                calls.append((address, *args))
                if address == memset:
                    cpu.mem_write(args[0], bytes([args[1] & 0xff]) * args[2])
                cpu.reg_write(ARGS[0], args[0])
                cpu.reg_write(registers.UC_ARM64_REG_PC, cpu.reg_read(registers.UC_ARM64_REG_LR))

            uc.hook_add(UC_HOOK_CODE, on_call)
            uc.emu_start(SDK + 0x3712f4, STOP, count=3000)
            self.assertEqual(uc.reg_read(registers.UC_ARM64_REG_PC), STOP)
            return calls, bytes(uc.mem_read(buffer, 0xb000))

        original = run("original.bin")
        self.assertEqual(run("rebuilt.bin"), original)
        self.assertEqual(original[0][-1], (attach, buffer + 0x10c0, buffer + 0x40, 16, buffer + 0x2c0, 64))
        self.assertEqual(original[1][0x1100:0x1108], struct.pack("<I", 8) + b"\x7f" * 4)

    def test_tls_central_heap_records_spans_and_cleans_up_mapping_failure(self):
        init, memset, physical, destroy = (SDK + rva for rva in (0x649cb0, 0x643a10, 0x64a0f0, 0x649c10))
        rva = 0x130680

        def run(filename, size, virtual, failure):
            uc = self.sdk_cpu(rva, filename, (init, memset, physical, destroy))
            uc.mem_map(DATA + 0x1000, size - 0x1000)
            uc.mem_write(DATA, b"\xa5" * size)
            for reg, value in zip(ARGS, (DATA, DATA, size, virtual, 1)):
                uc.reg_write(reg, value)
            calls = []

            def on_call(cpu, address, size, user_data):
                if address not in (init, memset, physical, destroy):
                    return
                count = 3 if address in (memset, physical) else 2 if address == init else 1
                args = tuple(cpu.reg_read(reg) for reg in ARGS[:count])
                calls.append((address, *args))
                result = 0
                if address == memset:
                    cpu.mem_write(args[0], bytes([args[1] & 255]) * args[2])
                    result = args[0]
                elif address == init:
                    if failure == init:
                        result = 11
                    else:
                        cpu.mem_write(args[0], b"\x01" + bytes(7))
                elif address == physical and failure == physical:
                    result = 12
                elif address == destroy:
                    cpu.mem_write(args[0], b"\x00")
                cpu.reg_write(ARGS[0], result)
                cpu.reg_write(registers.UC_ARM64_REG_PC, cpu.reg_read(registers.UC_ARM64_REG_LR))

            uc.hook_add(UC_HOOK_CODE, on_call)
            uc.emu_start(SDK + rva, STOP, count=10000)
            self.assertEqual(uc.reg_read(registers.UC_ARM64_REG_PC), STOP)
            return uc.reg_read(ARGS[0]), calls, bytes(uc.mem_read(DATA, size))

        cases = [(0x8000, 0, None, 0), (0x110000, 1, None, 0), (0x2000, 0, None, 22),
                 (0x8000, 1, physical, 12), (0x8000, 0, init, 11)]
        for size, virtual, failure, status in cases:
            with self.subTest(size=hex(size), virtual=virtual, failure=failure):
                original = run("original.bin", size, virtual, failure)
                result, calls, state = run("rebuilt.bin", size, virtual, failure)
                self.assertEqual((result, calls), original[:2])
                mismatch = next((i for i, (a, b) in enumerate(zip(state, original[2])) if a != b), None)
                self.assertIsNone(mismatch, f"first heap byte difference at offset {mismatch}")
                self.assertEqual(result, status)
                if status == 0:
                    pages, table, tags, mapped = struct.unpack_from("<4Q", state)
                    self.assertEqual((pages, table, tags), (size // 0x1000, DATA + 0xa40, DATA + 0xa40 + 8 * pages))
                    self.assertEqual(mapped, tags + pages if virtual else 0)
                    metadata_page, = struct.unpack_from("<Q", state, 0x48)
                    span = metadata_page + 0x90
                    self.assertEqual(struct.unpack_from("<Q", state, 0xa40 + 8 * (pages - 1))[0], span)
                    self.assertEqual(struct.unpack_from("<H", state, metadata_page - DATA + 0x18)[0], 33)
                if failure == physical:
                    self.assertEqual(calls[-1], (destroy, DATA + 0x38))
                    self.assertEqual(state[:8], bytes(8))

    def test_central_heap_dispatches_small_pages_and_large_alignment(self):
        attempt, release, small, pages, aligned = (
            SDK + rva for rva in (0x649c30, 0x649be0, 0x64a490, 0x64a4a0, 0x64a4b0))
        class_slot, size_slot = SDK + 0xb66cc8, SDK + 0xb66cd8
        central, span, result = DATA + 0x100, DATA + 0xa00, DATA + 0xb00
        choices = bytearray(192)
        choices[2:4] = bytes((1, 2))
        lock = [(attempt, central + 0x38)]
        unlock = [(release, central + 0x38)]
        cases = [
            (0, 8, 0x1000, []),
            (8, 12, 0, []),
            (20, 16, result, [*lock, (small, central, 2, 16, 0), *unlock]),
            (0x2001, 16, result, [*lock, (pages, central, 3), *unlock]),
            (0x1000, 0x4000, result, [*lock, (aligned, central, 1, 0x4000), *unlock]),
        ]
        counts = {attempt: 1, release: 1, small: 4, pages: 2, aligned: 3}
        for size, alignment, returned, expected in cases:
            for filename in ("original.bin", "rebuilt.bin"):
                with self.subTest(size=hex(size), alignment=alignment, filename=filename):
                    uc = self.sdk_cpu(0x135ad0, filename, (*counts, class_slot, size_slot))
                    uc.mem_write(DATA, struct.pack("<Q", central))
                    uc.mem_write(central + 0x30, struct.pack("<Q", 0x1000))
                    uc.mem_write(class_slot, struct.pack("<Q", DATA + 0x700))
                    uc.mem_write(size_slot, struct.pack("<Q", DATA + 0x800))
                    uc.mem_write(DATA + 0x700, struct.pack("<6H", 0, 0, 0, 24, 0, 48))
                    uc.mem_write(DATA + 0x800, bytes(choices))
                    uc.mem_write(span + 0x18, struct.pack("<Q", result))
                    for reg, value in zip(ARGS, (DATA, size, alignment)):
                        uc.reg_write(reg, value)
                    calls = []

                    def on_call(cpu, address, size, user_data):
                        if address not in counts:
                            return
                        calls.append((address, *(cpu.reg_read(reg) for reg in ARGS[:counts[address]])))
                        value = result if address == small else span if address in (pages, aligned) else 0
                        cpu.reg_write(ARGS[0], value)
                        cpu.reg_write(registers.UC_ARM64_REG_PC, cpu.reg_read(registers.UC_ARM64_REG_LR))

                    uc.hook_add(UC_HOOK_CODE, on_call)
                    uc.emu_start(SDK + 0x135ad0, STOP, count=1000)
                    self.assertEqual(uc.reg_read(registers.UC_ARM64_REG_PC), STOP)
                    self.assertEqual(uc.reg_read(ARGS[0]), returned)
                    self.assertEqual(calls, expected)

    def test_nlib_error_conversion_preserves_tls_code_and_errno(self):
        once, set_value, callback = (SDK + rva for rva in (0x64a020, 0x646890, 0x127980))
        slot, control, table = (SDK + rva for rva in (0xb7b920, 0xb8ccb8, 0x920b60))
        codes = [0, 0x74, 0x202, 0x203, 0x403, 0x603, 0x803, 0xa03, 0xe02, 0xe03, 0x1002, 0x1003,
                 0x1203, 0x1403, 0x1603, 0x1803, 0x1a03, 0x3c02, 0x3c11, 0x3c12, 0x6402, 0x7802,
                 0x3e803, 0x3ea03, 0x3f203, 0x3f403, 0x64274, 0x7d402, 0x190002, 0x2f5c02, 0xdeadbeef]
        codes += [(description << 9) | 2 for description in (29, 31, 45, 46, 1999, 2000, 2999, 3000,
                                                              3001, 3002, 3003, 3004, 3005, 3199, 3200,
                                                              3499, 3500, 3999, 4000)]

        def run(filename):
            uc = self.sdk_cpu(0x127c60, filename, (once, set_value, slot, control, table))
            uc.mem_write(slot, struct.pack("<I", 7))
            uc.mem_write(table, struct.pack("<5I", 95, 95, 17, 95, 34))
            calls = []

            def on_call(cpu, address, size, user_data):
                if address in (once, set_value):
                    calls.append((address, cpu.reg_read(ARGS[0]), cpu.reg_read(ARGS[1])))
                    cpu.reg_write(registers.UC_ARM64_REG_PC, cpu.reg_read(registers.UC_ARM64_REG_LR))

            uc.hook_add(UC_HOOK_CODE, on_call)
            result = {}
            for code in codes:
                calls.clear()
                uc.reg_write(ARGS[0], code)
                uc.reg_write(registers.UC_ARM64_REG_LR, STOP)
                uc.emu_start(SDK + 0x127c60, STOP, count=1000)
                self.assertEqual(uc.reg_read(registers.UC_ARM64_REG_PC), STOP)
                self.assertEqual(calls, [(once, control, callback), (set_value, 7, code & 0x3fffff)])
                result[code] = uc.reg_read(ARGS[0])
            return result

        original = run("original.bin")
        self.assertEqual(run("rebuilt.bin"), original)
        self.assertEqual(original[0x1003], 12)

    def test_virtual_region_reservation_and_mapping_bounds(self):
        reserve, insert, acquire, release, read, unread, map_pages, unmap, remove = (
            SDK + rva for rva in (0x146b90, 0x1468f0, 0x647350, 0x647360, 0x647320, 0x647330,
                                  0x17568c, 0x175694, 0x146030))
        lock, allocator, lower, upper, entry, output = (DATA + n for n in (0x10, 0x100, 0x200, 0x240, 0x280, 0x300))
        region, end = 0x20000000, 0x20020000
        cases = [
            (0x145ce0, output, 0x3000, 0, 0, [(acquire, lock), (reserve, allocator + 0x18),
                                             (insert, allocator + 0x10, entry), (release, lock)]),
            (0x145ce0, output, 0x200000, 0, 0x1803, [(acquire, lock), (reserve, allocator + 0x18), (release, lock)]),
            (0x146430, region + 0x1000, 0x3000, 0, 0, [(read, lock), (map_pages, region + 0x1000, 0x3000), (unread, lock)]),
            (0x146430, region + 0x1000, 0x4000, 0, 0xe03, [(read, lock), (unread, lock)]),
            (0x146430, region, 0x4000, 0xce01, 0x1203, [(read, lock), (map_pages, region, 0x4000), (unread, lock)]),
            (0x1465c0, region, 0, 0, 0, [(acquire, lock), (unmap, region, 0x4000), (remove, allocator, lower), (release, lock)]),
            (0x1465c0, region, 0, 0xd401, 0x803, [(acquire, lock), (unmap, region, 0x4000), (release, lock)]),
        ]
        for rva, arg, size, kernel, status, expected_calls in cases:
            for filename in ("original.bin", "rebuilt.bin"):
                with self.subTest(rva=hex(rva), arg=hex(arg), size=size, kernel=hex(kernel), filename=filename):
                    counts = {acquire: 1, release: 1, read: 1, unread: 1, reserve: 1,
                              insert: 2, map_pages: 2, unmap: 2, remove: 2}
                    uc = self.sdk_cpu(rva, filename, counts)
                    uc.mem_write(DATA + 0x40, struct.pack("<Q", allocator))
                    uc.mem_write(allocator + 0x10, struct.pack("<Q", upper))
                    uc.mem_write(upper, struct.pack("<6Q", lower, 0, 0, 0, end, 0))
                    uc.mem_write(lower, struct.pack("<6Q", 0, 0, upper, 1, region, 0x4000))
                    for reg, value in zip(ARGS, (DATA, arg, size)):
                        uc.reg_write(reg, value)
                    calls = []

                    def on_call(cpu, address, size, user_data):
                        if address not in counts:
                            return
                        calls.append((address, *(cpu.reg_read(reg) for reg in ARGS[:counts[address]])))
                        result = entry if address == reserve else kernel if address in (map_pages, unmap) else 0
                        cpu.reg_write(ARGS[0], result)
                        cpu.reg_write(registers.UC_ARM64_REG_PC, cpu.reg_read(registers.UC_ARM64_REG_LR))

                    uc.hook_add(UC_HOOK_CODE, on_call)
                    uc.emu_start(SDK + rva, STOP, count=1000)
                    self.assertEqual(uc.reg_read(registers.UC_ARM64_REG_PC), STOP)
                    self.assertEqual(uc.reg_read(ARGS[0]), status)
                    self.assertEqual(calls, expected_calls)
                    if rva == 0x145ce0 and status == 0:
                        self.assertEqual(struct.unpack("<Q", uc.mem_read(output, 8))[0], 0x20010000)
                        self.assertEqual(struct.unpack("<2Q", uc.mem_read(entry + 0x20, 16)), (0x20010000, size))

    def test_self_relocations_match_the_original(self):
        def relocate(payload, dynamic_rva, compiled):
            uc = self.cpu(0x1a40, compiled)
            uc.mem_map(DATA, 0x10000)
            uc.mem_write(DATA, payload)
            uc.reg_write(ARGS[0], DATA)
            uc.reg_write(ARGS[1], DATA + dynamic_rva)
            uc.emu_start(RTLD + 0x1a40, STOP, count=10000)
            self.assertEqual(uc.reg_read(registers.UC_ARM64_REG_PC), STOP)
            return bytes(uc.mem_read(DATA, len(payload)))

        original = bytes(self.image.nso.image)
        self.assertEqual(relocate(original, 0x4008, False), relocate(original, 0x4008, True))

        # A RELA entry, a direct RELR entry, and a bitmap that relocates two slots.
        payload = bytearray(0x1000)
        entries = [(7, 0x180), (9, 24), (0x6ffffff9, 1), (36, 0x200), (35, 16), (37, 8), (0, 0)]
        for i, (tag, value) in enumerate(entries):
            struct.pack_into("<qQ", payload, i * 16, tag, value)
        struct.pack_into("<QQq", payload, 0x180, 0x300, 1027, -0x80)
        struct.pack_into("<QQ", payload, 0x200, 0x308, 1 | (1 << 1) | (1 << 4))
        struct.pack_into("<5Q", payload, 0x308, 1, 2, 3, 4, 5)
        left = relocate(bytes(payload), 0, False)
        self.assertEqual(left, relocate(bytes(payload), 0, True))
        self.assertEqual(struct.unpack_from("<6Q", left, 0x300), (DATA - 0x80, DATA + 1, DATA + 2, 3, 4, DATA + 5))


if __name__ == "__main__":
    unittest.main()
