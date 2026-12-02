"""Track integer values in the short instruction slices that dispatch jump tables."""

# The FP/SIMD classification uses masks from the MIT-licensed EoWRecomp lifter.
# Copyright (c) 2026 Peiikai and EoWRecomp contributors. See licenses/EoWRecomp-MIT.txt.

from .lifter import Unsupported, bits, decode_bit_masks, ones, ror, sext


FRAME_ORIGIN = (1 << 64) - (1 << 20)
FRAME_SIZE = 1 << 16


def extend(value, option):
    if value is None:
        return None
    size = 8 << (option & 3)
    value &= ones(size)
    return sext(value, size) if option & 4 else value


def shift(value, kind, amount, width):
    if value is None:
        return None
    value &= ones(width)
    if kind == 0:
        return value << amount
    if kind == 1:
        return value >> amount
    if kind == 2:
        return sext(value, width) >> amount
    return ror(value, amount, width)


class TableValues:
    """Known register values only. Unknown inputs cannot produce a target."""

    def __init__(self, image):
        self.image = image
        self.registers = [None] * 32
        self.registers[31] = FRAME_ORIGIN
        self.flags = None
        self.frame = {}

    def copy(self):
        clone = TableValues(self.image)
        clone.registers = self.registers.copy()
        clone.flags = self.flags
        clone.frame = self.frame.copy()
        return clone

    def read(self, reg, width=64, sp=False):
        value = 0 if reg == 31 and not sp else self.registers[reg]
        return None if value is None else value & ones(width)

    def write(self, reg, value, width=64, sp=False):
        if reg != 31 or sp:
            self.registers[reg] = None if value is None else value & ones(width)

    def load(self, address, size, signed=False):
        if address is None:
            return None
        if self.in_frame(address):
            contents = [self.frame.get(address + i) for i in range(size)]
            return None if None in contents else int.from_bytes(bytes(contents), "little", signed=signed)
        n = self.image.nso
        rva = address - self.image.base
        if not any(start <= rva <= start + length - size for start, length in (n.text, n.rodata)):
            return None
        return int.from_bytes(n.image[rva:rva + size], "little", signed=signed)

    @staticmethod
    def in_frame(address):
        return address is not None and abs(address - FRAME_ORIGIN) < FRAME_SIZE

    def store(self, address, size, value):
        if self.in_frame(address):
            for i in range(size):
                self.frame[address + i] = None if value is None else (value >> (8 * i)) & 0xff

    def arithmetic(self, rd, left, right, width, subtract, set_flags, sp=False):
        mask = ones(width)
        value = None
        if left is not None and right is not None:
            left, right = left & mask, right & mask
            if subtract:
                right ^= mask
            total = left + right + subtract
            value = total & mask
            if set_flags:
                sign = 1 << (width - 1)
                overflow = bool((left ^ value) & (right ^ value) & sign)
                self.flags = bool(value & sign), value == 0, total > mask, overflow
        elif set_flags:
            self.flags = None
        self.write(rd, value, width, sp=sp and not set_flags)

    def condition(self, cond):
        if cond >= 14:
            return True
        if self.flags is None:
            return None
        n, z, c, v = self.flags
        return (z, c, n, v, c and not z, n == v, n == v and not z)[cond >> 1] ^ bool(cond & 1)

    def step(self, w, pc):
        """Return the next address, or None for a transfer without a known path."""
        rd, rn, rm = w & 31, bits(w, 5, 5), bits(w, 16, 5)
        width = 64 if w >> 31 else 32
        op = w & 0x1f000000
        if op == 0x10000000:  # ADR / ADRP
            offset = sext((bits(w, 5, 19) << 2) | bits(w, 29, 2), 21)
            address = (pc & ~0xfff) + (offset << 12) if w >> 31 else pc + offset
            self.write(rd, address)
        elif op == 0x11000000 and not w & (1 << 23):  # ADD / SUB immediate
            immediate = bits(w, 10, 12) << (12 if w & (1 << 22) else 0)
            self.arithmetic(rd, self.read(rn, width, sp=True), immediate, width,
                            bits(w, 30, 1), bits(w, 29, 1), sp=True)
        elif op == 0x0b000000:  # ADD / SUB shifted or extended register
            sp = bool(w & (1 << 21))
            if sp:
                value = extend(self.read(rm), bits(w, 13, 3))
                right = None if value is None else value << bits(w, 10, 3)
            else:
                right = shift(self.read(rm), bits(w, 22, 2), bits(w, 10, 6), width)
            self.arithmetic(rd, self.read(rn, width, sp=sp), right, width,
                            bits(w, 30, 1), bits(w, 29, 1), sp=sp)
        elif op == 0x0a000000:  # Logical shifted register, including MOV.
            right = shift(self.read(rm), bits(w, 22, 2), bits(w, 10, 6), width)
            if right is not None and w & (1 << 21):
                right = ~right
            self.logical(rd, self.read(rn, width), right, width, bits(w, 29, 2))
        elif w & 0x1f800000 == 0x12000000:  # Logical immediate
            mask, _ = decode_bit_masks(bits(w, 22, 1), bits(w, 10, 6), bits(w, 16, 6), width, True)
            self.logical(rd, self.read(rn, width), mask, width, bits(w, 29, 2))
        elif w & 0x1f800000 == 0x12800000:  # MOVN / MOVZ / MOVK
            pos = bits(w, 21, 2) * 16
            value = bits(w, 5, 16) << pos
            kind = bits(w, 29, 2)
            if kind == 0:
                value = ~value
            elif kind == 3:
                previous = self.read(rd, width)
                value = None if previous is None else (previous & ~(0xffff << pos)) | value
            self.write(rd, value, width)
        elif w & 0x1f800000 == 0x13000000:  # Bitfield instructions and their shift/extend aliases.
            self.bitfield(w, rd, rn, width)
        elif op == 0x1b000000:
            self.multiply(w, rd, rn, rm, width)
        elif w & 0x1fe0f000 == 0x1ac02000:  # Variable shifts
            amount = self.read(rm, width)
            value = None if amount is None else shift(self.read(rn, width), bits(w, 10, 2), amount % width, width)
            self.write(rd, value, width)
        elif w & 0x1fe00000 == 0x1a800000:  # Conditional select leaves the flags intact.
            cond = self.condition(bits(w, 12, 4))
            val = None if cond is None else self.read(rn if cond else rm, width)
            if val is not None and not cond:
                if w & (1 << 30):
                    val = ~val
                val += bits(w, 10, 1)
            self.write(rd, val, width)
        elif w & 0xff000010 == 0x54000000:  # B.cond
            cond = self.condition(w & 15)
            if cond is None:
                return None
            return pc + (4 * sext(bits(w, 5, 19), 19) if cond else 4)
        elif w & 0x7e000000 in (0x34000000, 0x36000000):  # CBZ / TBZ and inverses.
            bit_test = bool(w & (1 << 25))
            value = self.read(rd, 64 if bit_test else width)
            if value is None:
                return None
            field = 14 if bit_test else 19
            tested = value >> ((w >> 31) * 32 + bits(w, 19, 5)) & 1 if bit_test else value
            taken = bool(tested) == bool(w & (1 << 24))
            return pc + (4 * sext(bits(w, 5, field), field) if taken else 4)
        elif w & 0xfc000000 == 0x14000000:  # B
            return pc + 4 * sext(w & 0x3ffffff, 26)
        elif w & 0x3b000000 == 0x18000000:  # Literal loads
            kind = bits(w, 30, 2)
            if not w & (1 << 26) and kind != 3:
                size = 8 if kind == 1 else 4
                self.write(rd, self.load(pc + 4 * sext(bits(w, 5, 19), 19), size, kind == 2))
        elif w & 0x3a000000 == 0x28000000:  # Load/store pair
            self.pair(w, rd, rn)
        elif w & 0x3a000000 == 0x38000000:  # Load/store register
            self.memory(w, rd, rn, rm)
        elif w & 0x3ffffc00 == 0x08dffc00:  # LDAR
            self.write(rd, self.load(self.read(rn, sp=True), 1 << (w >> 30)), width)
        elif w & 0xfffff01f == 0xd503201f:  # NOP and other hints
            pass
        elif bits(w, 25, 3) == 7:
            self.fp_effects(w, rd)
        elif op in (0x1a000000, 0x12000000, 0x13000000):
            self.write(rd, None)
            self.flags = None
        else:
            return None
        return pc + 4

    def logical(self, rd, left, right, width, kind):
        value = None
        if left is not None and right is not None:
            if kind in (0, 3):
                value = left & right
            elif kind == 1:
                value = left | right
            else:
                value = left ^ right
        if kind == 3:
            self.flags = None if value is None else (
                bool(value & (1 << (width - 1))), (value & ones(width)) == 0, False, False)
        self.write(rd, value, width)

    def bitfield(self, w, rd, rn, width):
        src = self.read(rn, width)
        kind = bits(w, 29, 2)
        pos, stop = bits(w, 16, 6), bits(w, 10, 6)
        select, tail = decode_bit_masks(bits(w, 22, 1), stop, pos, width, False)
        old = self.read(rd, width) if kind == 1 else 0
        value = None
        if src is not None and old is not None:
            low = (old & ~select) | (ror(src, pos, width) & select)
            high = ones(width) if kind == 0 and src & (1 << stop) else old
            value = (high & ~tail) | (low & tail)
        self.write(rd, value, width)

    def multiply(self, w, rd, rn, rm, width):
        mode = bits(w, 21, 3)
        left, right, addend = self.read(rn, width), self.read(rm, width), self.read(bits(w, 10, 5), width)
        value = None
        if left is not None and right is not None and addend is not None and mode in (0, 1, 5):
            if mode:
                option = 6 if mode == 1 else 2
                left, right = extend(left, option), extend(right, option)
            product = left * right
            value = addend - product if w & (1 << 15) else addend + product
        self.write(rd, value, width)

    def fp_effects(self, w, rd):
        # Vector values are irrelevant to the address calculation. Conversions
        # that write a general register and FP compares still clobber that state.
        if ((w & 0x5f20fc00 == 0x1e200000 and bits(w, 16, 3) in (0, 1, 4, 5, 6))
                or (w & 0x5f200000 == 0x1e000000 and bits(w, 16, 3) in (0, 1))
                or (w & 0x9fe08400 == 0x0e000400 and bits(w, 29, 1) == 0 and bits(w, 11, 4) in (5, 7))):
            self.write(rd, None)
        if w & 0x5f203c00 == 0x1e202000 or w & 0x5f200c00 in (0x1e200400, 0x1e200c00):
            self.flags = None

    def pair(self, w, rd, rn):
        vector = bool(w & (1 << 26))
        mode, size = bits(w, 23, 2), (4 << (w >> 30)) if vector else (8 if w >> 30 == 2 else 4)
        offset = sext(bits(w, 15, 7), 7) * size
        base = self.read(rn, sp=True)
        address = None if base is None else base + (0 if mode == 1 else offset)
        if mode in (1, 3):
            self.write(rn, None if base is None else base + offset, sp=True)
        second = None if address is None else address + size
        rt2 = bits(w, 10, 5)
        if not w & (1 << 22):
            self.store(address, size, None if vector else self.read(rd))
            self.store(second, size, None if vector else self.read(rt2))
        elif not vector:
            signed = w >> 30 == 1
            self.write(rd, self.load(address, size, signed), 64 if signed else 8 * size)
            self.write(rt2, self.load(second, size, signed), 64 if signed else 8 * size)

    def memory(self, w, rd, rn, rm):
        base, size, kind = self.read(rn, sp=True), 1 << (w >> 30), bits(w, 22, 2)
        vector = bool(w & (1 << 26))
        if vector and kind & 2:
            size = 16
        post = False
        if w & (1 << 24):  # Unsigned immediate
            offset = bits(w, 10, 12) * size
        elif w & (1 << 21):  # Register offset
            val = extend(self.read(rm), bits(w, 13, 3))
            offset = None if val is None else val * (size if w & (1 << 12) else 1)
        else:
            offset = sext(bits(w, 12, 9), 9)
            mode = bits(w, 10, 2)
            post = mode == 1
            if mode in (1, 3):
                self.write(rn, None if base is None else base + offset, sp=True)
        address = None if base is None or offset is None else base + (0 if post else offset)
        if kind == 0 or vector and kind == 2:
            self.store(address, size, None if vector else self.read(rd))
        elif not vector and not (size == 8 and kind >= 2):
            width = 32 if kind == 3 or (kind == 1 and size < 8) else 64
            self.write(rd, self.load(address, size, signed=kind >= 2), width)

    def advance(self, start, stop):
        pc = start
        for _ in range(64):
            if pc == stop:
                return True
            if pc is None or not self.image.in_text(pc):
                return False
            try:
                pc = self.step(self.image.word(pc), pc)
            except Unsupported:
                return False
        return pc == stop
