"""Optional Capstone listings with a standard-library instruction decoder fallback."""

from importlib.util import find_spec
import struct

from .lifter import COND_NAMES, Unsupported, bits, decode_bit_masks, sext


def disassembler(skipdata=False):
    if find_spec("capstone") is None:
        return WordListing()
    import capstone

    decoder = capstone.Cs(capstone.CS_ARCH_ARM64, capstone.CS_MODE_ARM)
    decoder.skipdata = skipdata
    return decoder


def reg(r, wide, stack=False):
    if r == 31:
        return ("sp" if wide else "wsp") if stack else ("xzr" if wide else "wzr")
    return f"{'x' if wide else 'w'}{r}"


def imm(v):
    return f"#{v}" if abs(v) < 10 else f"#{v:#x}"


def memory_operand(rn, offset, mode=0):
    base = reg(rn, True, stack=True)
    if mode == 1:
        return f"[{base}], {imm(offset)}"
    dest = f"[{base}, {imm(offset)}]" if offset else f"[{base}]"
    return dest + ("!" if mode == 3 else "")


def transfer_word(w, pc):
    if w & 0x7c000000 == 0x14000000:
        return ("bl" if w >> 31 else "b"), imm(pc + 4 * sext(w & 0x3ffffff, 26))
    if w & 0xff000010 == 0x54000000:
        return f"b.{COND_NAMES[w & 15]}", imm(pc + 4 * sext(bits(w, 5, 19), 19))
    if w & 0x7e000000 in (0x34000000, 0x36000000):
        negate = bool(w & (1 << 24))
        if w & (1 << 25):
            bit = (w >> 31) * 32 + bits(w, 19, 5)
            at = pc + 4 * sext(bits(w, 5, 14), 14)
            return ("tbnz" if negate else "tbz"), f"{reg(w & 31, bit >= 32)}, {imm(bit)}, {imm(at)}"
        at = pc + 4 * sext(bits(w, 5, 19), 19)
        return ("cbnz" if negate else "cbz"), f"{reg(w & 31, w >> 31)}, {imm(at)}"
    opcode = w & 0xfffffc1f
    indirect = {0xd61f0000: "br", 0xd63f0000: "blr", 0xd65f0000: "ret"}.get(opcode)
    if indirect:
        rn = bits(w, 5, 5)
        return indirect, "" if indirect == "ret" and rn == 30 else reg(rn, True)
    trap = {0xd4000001: "svc", 0xd4200000: "brk", 0xd4400000: "hlt"}.get(w & 0xffe0001f)
    if trap:
        return trap, imm(bits(w, 5, 16))
    return None


def data_word(w, pc):
    rd, rn, rm = w & 31, bits(w, 5, 5), bits(w, 16, 5)
    wide = bool(w >> 31)
    if w & 0x1f000000 == 0x10000000:
        offset = sext((bits(w, 5, 19) << 2) | bits(w, 29, 2), 21)
        address = (pc & ~0xfff) + (offset << 12) if wide else pc + offset
        return ("adrp" if wide else "adr"), f"{reg(rd, True)}, {imm(address)}"
    if w & 0x1f800000 == 0x11000000:
        value = bits(w, 10, 12) << (12 if w & (1 << 22) else 0)
        op = "sub" if w & (1 << 30) else "add"
        flags = bool(w & (1 << 29))
        if flags and rd == 31:
            return ("cmp" if op == "sub" else "cmn"), f"{reg(rn, wide, stack=True)}, {imm(value)}"
        if op == "add" and not value and not flags and (rd == 31 or rn == 31):
            return "mov", f"{reg(rd, wide, stack=True)}, {reg(rn, wide, stack=True)}"
        return op + ("s" if flags else ""), f"{reg(rd, wide, stack=not flags)}, {reg(rn, wide, stack=True)}, {imm(value)}"
    if w & 0x7fe0ffe0 == 0x2a0003e0:
        return "mov", f"{reg(rd, wide)}, {reg(rm, wide)}"
    if w & 0x1f200000 == 0x0b000000 and bits(w, 22, 2) < 3:
        op = "sub" if w & (1 << 30) else "add"
        flags = bool(w & (1 << 29))
        amount = bits(w, 10, 6)
        shift = ("lsl", "lsr", "asr")[bits(w, 22, 2)]
        args = f"{reg(rn, wide)}, {reg(rm, wide)}" + (f", {shift} {imm(amount)}" if amount else "")
        if flags and rd == 31:
            return ("cmp" if op == "sub" else "cmn"), args
        return op + ("s" if flags else ""), f"{reg(rd, wide)}, {args}"
    if w & 0x1f800000 == 0x12800000:
        value, pos, op = bits(w, 5, 16), bits(w, 21, 2) * 16, bits(w, 29, 2)
        if op == 3:
            return "movk", f"{reg(rd, wide)}, {imm(value)}" + (f", lsl {imm(pos)}" if pos else "")
        if op in (0, 2):
            value = value << pos
            return "mov", f"{reg(rd, wide)}, {imm(~value if op == 0 else value)}"
    if w & 0x7f8003e0 == 0x320003e0:
        try:
            value, _ = decode_bit_masks(bits(w, 22, 1), bits(w, 10, 6), bits(w, 16, 6), 64 if wide else 32, True)
        except Unsupported:
            return None
        return "mov", f"{reg(rd, wide)}, {imm(value)}"
    return None


def load_store_word(w):
    rd, rn, size = w & 31, bits(w, 5, 5), w >> 30
    if w & 0x3ffffc00 in (0x08dffc00, 0x089ffc00):
        op = "ldar" if w & (1 << 22) else "stlr"
        return op + ("b", "h", "", "")[size], f"{reg(rd, size == 3)}, {memory_operand(rn, 0)}"
    if w & 0x3e000000 == 0x28000000 and size in (0, 2):
        offset = sext(bits(w, 15, 7), 7) * (8 if size == 2 else 4)
        op = "ldp" if w & (1 << 22) else "stp"
        return op, f"{reg(rd, size == 2)}, {reg(bits(w, 10, 5), size == 2)}, {memory_operand(rn, offset, bits(w, 23, 2))}"
    opc, vec = bits(w, 22, 2), bool(w & (1 << 26))
    mode = bits(w, 10, 2)
    if w & 0x3b000000 == 0x39000000:
        scale = 16 if vec and opc & 2 else 1 << size
        dest = memory_operand(rn, bits(w, 10, 12) * scale)
        form = "r"
    elif w & 0x3b200c00 == 0x38200800:
        option = bits(w, 13, 3)
        extension = {2: "uxtw", 3: "lsl", 6: "sxtw", 7: "sxtx"}.get(option)
        if extension is None:
            return None
        amount = (4 if vec and opc & 2 else size) if w & (1 << 12) else 0
        address = f"{reg(rn, True, stack=True)}, {reg(bits(w, 16, 5), option & 1)}"
        if amount or option != 3:
            address += f", {extension}" + (f" {imm(amount)}" if amount else "")
        dest = f"[{address}]"
        form = "r"
    elif w & 0x3b200000 == 0x38000000 and mode != 2:
        dest = memory_operand(rn, sext(bits(w, 12, 9), 9), mode)
        form = "r" if mode else "ur"
    else:
        return None
    op, suffix = ("ld" if opc else "st") + form, ""
    if vec:
        op = ("ld" if opc & 1 else "st") + form
        target = f"{'q' if opc & 2 else 'bhsd'[size]}{rd}"
    elif opc < 2:
        target = reg(rd, size == 3)
        suffix = ("b", "h", "", "")[size]
    elif size < 3:
        target = reg(rd, opc == 2)
        suffix = ("sb", "sh", "sw")[size]
    else:
        return None
    return op + suffix, f"{target}, {dest}"


class WordListing:
    """Render common instructions and preserve each unsupported word verbatim."""

    def disasm_lite(self, data, start):
        for i, (word,) in enumerate(struct.iter_unpack("<I", data)):
            pc = start + 4 * i
            if word == 0xd503201f:
                op, args = "nop", ""
            elif word & 0xffffff1f == 0xd503241f:
                op, args = "bti", ""
            else:
                op, args = (transfer_word(word, pc) or data_word(word, pc) or load_store_word(word)
                            or (".word", f"0x{word:08x}"))
            yield pc, 4, op, args
