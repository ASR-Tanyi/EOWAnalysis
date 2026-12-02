"""Metadata for the AArch64 NSOs in this ExeFS. Internal addresses are analysis VAs."""

from array import array
from bisect import bisect_right
from collections import Counter
from dataclasses import dataclass
from pathlib import Path
import struct
import sys

from aarch64.lifter import Insn, Lifter, Unsupported, hx
from nso import Nso, U64

ROOT = Path(__file__).resolve().parents[1]

# Stable analysis addresses for comparing artifacts across runs.
BASE = dict(rtld=0x6FFF000000, main=0x7000000000, subsdk0=0x7008000000,
            subsdk1=0x700A000000, sdk=0x700C000000)
SDK_START = "_ZN2nn4init5StartEmmPFvvES2_S2_"


def program_id(exefs):
    data = (exefs / "main.npdm").read_bytes()
    if data[:4] != b"META":
        raise ValueError("Expected META in main.npdm")
    aci, size = struct.unpack_from("<II", data, 0x70)
    if size < 0x18 or aci + size > len(data) or data[aci:aci + 4] != b"ACI0":
        raise ValueError("Invalid ACI0 range in main.npdm")
    return f"{U64.unpack_from(data, aci + 0x10)[0]:016X}"


def relr_slots(image, start, size):
    """ELF64 RELR stores an address followed by zero or more 63-slot bitmaps."""
    if size % 8 or start + size > len(image):
        raise ValueError("Invalid RELR table")
    cursor = None
    for (entry,) in struct.iter_unpack("<Q", memoryview(image)[start:start + size]):
        if not entry & 1:
            if entry % 8 or entry + 8 > len(image):
                raise ValueError("Invalid RELR address")
            yield entry
            cursor = entry + 8
        else:
            if cursor is None:
                raise ValueError("RELR bitmap has no base address")
            bits = entry >> 1
            while bits:
                bit = bits & -bits
                address = cursor + 8 * (bit.bit_length() - 1)
                if address + 8 > len(image):
                    raise ValueError("RELR bitmap points outside the image")
                yield address
                bits ^= bit
            cursor += 63 * 8


@dataclass(frozen=True, slots=True)
class Function:
    start: int
    end: int
    name: str
    evidence: str


class Image:
    def __init__(self, exefs, name):
        self.name, self.base = name, BASE[name]
        n = self.nso = Nso(exefs / name)
        self.sha256, self.build_id = n.sha256, n.build_id
        self.segments = {"text": n.text, "rodata": n.rodata, "data": n.data,
                         "bss": (n.bss_start, n.bss_end - n.bss_start)}
        if any(base > self.base and self.base + n.size > base for base in BASE.values()):
            raise ValueError(f"{name}: analysis addresses overlap another module")

        self.symbols = n.symbols
        self.lo, self.hi = self.base + n.text[0], self.base + sum(n.text)
        self.words = array("I")
        self.words.frombytes(n.view(*n.text))
        if sys.byteorder != "little":
            self.words.byteswap()
        self.lifter = Lifter()
        self.cache = {}
        self.stats = Counter()
        self._unwind_starts = None

    def in_text(self, address):
        return self.lo <= address < self.hi and address % 4 == 0

    def word(self, address):
        return self.words[(address - self.lo) // 4]

    def lift(self, address):
        if address not in self.cache:
            try:
                self.cache[address] = self.lifter.lift(self.word(address), address)
            except Unsupported as exc:
                self.stats["unsupported"] += 1
                self.cache[address] = Insn("trap", f"rt_udf(c, {hx(address)}); /* {exc} */")
        return self.cache[address]

    def function_window(self, address):
        if self._unwind_starts is None:
            self._unwind_starts = sorted(start for start, _ in self.unwind_ranges())
        starts = self._unwind_starts
        index = bisect_right(starts, address) - 1
        lo = starts[index] if index >= 0 else self.lo
        hi = starts[index + 1] if index + 1 < len(starts) else self.hi
        return lo, hi

    def local_pointers(self):
        """Relocated slots with a destination in this module's address space."""
        n = self.nso
        for slot, kind, symbol, addend in n.relocs:
            if kind == 257 and self.symbols[symbol][3]:
                target = self.symbols[symbol][4] + addend
            elif kind == 1027:
                target = addend
            else:
                continue
            yield self.base + slot, self.base + target, "RELA"
        if 36 in n.dyn:
            if n.dyn.get(37) != 8:
                raise ValueError("Unsupported RELR entry size")
            for slot in relr_slots(n.image, n.dyn[36], n.dyn[35]):
                yield self.base + slot, self.base + n.u64(slot), "RELR"

    def code_pointers(self):
        """Relocated data slots pointing into .text; these establish no call by themselves."""
        yield from (p for p in self.local_pointers() if self.in_text(p[1]))

    def unwind_ranges(self):
        """Read actual FDE extents, validating both PC encodings against the header."""
        n = self.nso
        h = n.eh_start
        data = n.image
        if data[h:h + 4] != bytes.fromhex("01 1b 03 3b"):
            raise ValueError(f"{self.name}: unsupported .eh_frame_hdr encoding")
        count = n.u32(h + 8)
        if h + 12 + count * 8 > n.eh_end:
            raise ValueError("Truncated unwind index")
        table = memoryview(data)[h + 12:h + 12 + count * 8]
        for rel_pc, rel_fde in struct.iter_unpack("<ii", table):
            fde = h + rel_fde
            if fde < 0 or fde + 16 > len(data) or not 12 <= n.u32(fde) <= len(data) - fde - 4:
                raise ValueError("Invalid FDE length")
            delta, size = struct.unpack_from("<iI", data, fde + 8)
            start = h + rel_pc
            if (fde + 8 + delta != start or not self.in_text(self.base + start)
                    or not size or size % 4 or self.base + start + size > self.hi):
                raise ValueError(f"{self.name}: invalid or unsupported FDE at {fde:#x}")
            yield self.base + start, self.base + start + size

    def plt_stubs(self):
        """Verify the ADRP/LDR/ADD/BR stub and its GOT slot against JUMP_SLOT."""
        slots = {slot: index for slot, kind, index, _ in self.nso.relocs if kind == 1026}
        data = self.nso.image
        needle = bytes.fromhex("20 02 1f d6")  # BR X17
        pos = self.nso.text[0]
        stop = pos + self.nso.text[1]
        while True:
            end = data.find(needle, pos, stop)
            if end < 0:
                break
            pos = end + 1
            if end % 4 or end < self.nso.text[0] + 12:
                continue
            entry = end - 12
            adrp, load, add = struct.unpack_from("<III", data, entry)
            if (adrp & 0x9f00001f != 0x90000010 or load & 0xffc003ff != 0xf9400211
                    or add & 0xffc003ff != 0x91000210):
                continue
            offset = ((load >> 10) & 4095) * 8
            if offset != (add >> 10) & 4095:
                continue
            pages = ((adrp >> 5 & 0x7ffff) << 2) | (adrp >> 29 & 3)
            pages = (pages ^ 0x100000) - 0x100000
            slot = (entry & ~4095) + (pages << 12) + offset
            if slot in slots:
                yield self.base + entry, slots[slot], self.base + slot

    def functions(self):
        recovered = {a: Function(a, b, "", "FDE") for a, b in self.unwind_ranges()}
        self._unwind_starts = sorted(recovered)
        for name, info, _, section, rva, size in self.symbols:
            a = self.base + rva
            if not section or info & 15 != 2 or not self.in_text(a):
                continue
            previous = recovered.get(a)
            if previous is not None:
                if not previous.name:
                    recovered[a] = Function(a, previous.end, name, "FDE+symbol")
            elif size and not size % 4 and a + size <= self.hi:
                recovered[a] = Function(a, a + size, name, "symbol")
        self.stubs = {a: (idx, slot) for a, idx, slot in self.plt_stubs()}
        for a, (idx, _) in self.stubs.items():
            recovered[a] = Function(a, a + 16, "plt:" + self.symbols[idx][0], "PLT")
        ordered = sorted(recovered.values(), key=lambda f: f.start)
        if any(a.end > b.start for a, b in zip(ordered, ordered[1:])):
            raise ValueError(f"{self.name}: overlapping function evidence requires review")
        return ordered
