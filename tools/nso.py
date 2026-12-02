"""Read NSO0 images and their MOD0/ELF tables using the standard library."""

import hashlib
from pathlib import Path
import struct


U32 = struct.Struct("<I")
U64 = struct.Struct("<Q")
SEGMENT = struct.Struct("<III")
MOD0 = struct.Struct("<4s6i")
DYNAMIC = struct.Struct("<QQ")
SYMBOL = struct.Struct("<IBBHQQ")
RELA = struct.Struct("<QQq")
HEADER_SIZE = 0x100

DT_NULL = 0
DT_PLTRELSZ = 2
DT_STRTAB = 5
DT_SYMTAB = 6
DT_RELA = 7
DT_RELASZ = 8
DT_RELAENT = 9
DT_STRSZ = 10
DT_SYMENT = 11
DT_PLTREL = 20
DT_JMPREL = 23


def block_length(source, pos, length):
    if length == 15:
        while pos < len(source):
            extra = source[pos]
            pos += 1
            length += extra
            if extra != 255:
                break
        else:
            raise ValueError("Truncated LZ4 length")
    return pos, length


def decompress_lz4(source, size):
    """Decode a raw LZ4 block with an externally supplied output size."""
    source = memoryview(source)
    output = bytearray(size)
    read = written = 0
    while read < len(source):
        token = source[read]
        read, literal = block_length(source, read + 1, token >> 4)
        if read + literal > len(source) or written + literal > size:
            raise ValueError("LZ4 literal exceeds the block bounds")
        output[written:written + literal] = source[read:read + literal]
        written += literal
        read += literal
        if read == len(source):
            break
        if read + 2 > len(source):
            raise ValueError("Truncated LZ4 match offset")
        offset = source[read] | source[read + 1] << 8
        read, match = block_length(source, read + 2, token & 15)
        match += 4
        if offset == 0 or offset > written or written + match > size:
            raise ValueError("LZ4 match exceeds the block bounds")

        start = written - offset
        if match <= offset:
            output[written:written + match] = output[start:start + match]
        else:
            pattern = output[start:written]
            output[written:written + match] = (pattern * ((match + offset - 1) // offset))[:match]
        written += match
    if written != size:
        raise ValueError(f"LZ4 output size {written:#x} differs from {size:#x}")
    return output


class Nso:
    """Mapped, unrelocated NSO image with verified segments and dynamic records."""

    def __init__(self, path):
        path = Path(path)
        raw = path.read_bytes()
        if len(raw) < HEADER_SIZE or raw[:4] != b"NSO0":
            raise ValueError(f"{path.name} is not an NSO0 module")
        self.sha256 = hashlib.sha256(raw).hexdigest()
        build_id = raw[0x40:0x60]
        self.build_id = (build_id[:20] if build_id[20:] == bytes(12) else build_id).hex()
        flags, = U32.unpack_from(raw, 0xc)
        spans = [SEGMENT.unpack_from(raw, 0x10 + i * 0x10) for i in range(3)]
        self.text, self.rodata, self.data = [(rva, size) for _, rva, size in spans]
        bss_size, = U32.unpack_from(raw, 0x3c)
        if any(a + size > b for (a, size), (b, _) in zip(
                (self.text, self.rodata), (self.rodata, self.data))):
            raise ValueError(f"{path.name}: overlapping NSO memory segments")
        if self.text[0] % 4 or self.text[1] < 8 or self.text[1] % 4:
            raise ValueError(f"{path.name}: invalid text range")
        self.size = (sum(self.data) + bss_size + 0xfff) & ~0xfff
        self.image = bytearray(self.size)
        for i, (file_offset, rva, size) in enumerate(spans):
            packed, = U32.unpack_from(raw, 0x60 + i * 4)
            if file_offset < HEADER_SIZE or file_offset + packed > len(raw):
                raise ValueError(f"{path.name}: invalid NSO file segment {i}")
            payload = memoryview(raw)[file_offset:file_offset + packed]
            if flags & (1 << i):
                payload = decompress_lz4(payload, size)
            if len(payload) != size:
                raise ValueError(f"{path.name}: segment {i} has the wrong size")
            if flags & (8 << i) and hashlib.sha256(payload).digest() != raw[0xa0 + i * 32:0xc0 + i * 32]:
                raise ValueError(f"{path.name}: segment {i} hash mismatch")
            self.image[rva:rva + size] = payload
        self.read_mod0()
        self.dyn = self.read_dynamic()
        self.symbols = self.read_symbols(raw)
        self.relocs = self.read_relocations()

    def u32(self, offset):
        return U32.unpack_from(self.image, offset)[0]

    def u64(self, offset):
        return U64.unpack_from(self.image, offset)[0]

    def view(self, offset, size):
        if offset < 0 or size < 0 or offset + size > len(self.image):
            raise ValueError("NSO table exceeds the image")
        return memoryview(self.image)[offset:offset + size]

    def read_mod0(self):
        mod0 = self.text[0] + self.u32(self.text[0] + 4)
        magic, *offsets = MOD0.unpack(self.view(mod0, MOD0.size))
        if magic != b"MOD0":
            raise ValueError("Missing MOD0 header")
        self.dynamic, self.bss_start, self.bss_end, self.eh_start, self.eh_end, _ = (
            mod0 + relative for relative in offsets)
        self.view(self.bss_start, self.bss_end - self.bss_start)
        self.view(self.eh_start, self.eh_end - self.eh_start)

    def read_dynamic(self):
        start, size = self.data
        if not start <= self.dynamic < start + size:
            raise ValueError("MOD0 dynamic table falls outside .data")
        tags = {}
        for offset in range(self.dynamic, start + size - DYNAMIC.size + 1, DYNAMIC.size):
            tag, value = DYNAMIC.unpack_from(self.image, offset)
            if tag == DT_NULL:
                return tags
            tags.setdefault(tag, value)
        raise ValueError("Missing DT_NULL terminator")

    def read_symbols(self, header):
        # The NSO0 header gives the dynsym extent even in GNU-hash-only modules.
        relative, size = struct.unpack_from("<II", header, 0x98)
        start = self.rodata[0] + relative
        if (start != self.dyn.get(DT_SYMTAB) or size % SYMBOL.size or self.dyn.get(DT_SYMENT) != SYMBOL.size
                or relative + size > self.rodata[1]):
            raise ValueError("Inconsistent dynamic symbol table")
        strings = self.dyn.get(DT_STRTAB, -1)
        string_size = self.dyn.get(DT_STRSZ, -1)
        self.view(strings, string_size)
        end = strings + string_size
        symbols = []
        for name, info, other, section, value, length in SYMBOL.iter_unpack(self.view(start, size)):
            offset = strings + name
            stop = self.image.find(b"\0", offset, end)
            if stop == -1:
                raise ValueError("Invalid dynamic symbol name")
            symbols.append((self.image[offset:stop].decode("utf-8", "replace"), info, other, section, value, length))
        return symbols

    def read_relocations(self):
        relocations = []
        for tag, size_tag in ((DT_RELA, DT_RELASZ), (DT_JMPREL, DT_PLTRELSZ)):
            if tag not in self.dyn:
                continue
            size = self.dyn.get(size_tag, -1)
            if (size < 0 or size % RELA.size or self.dyn.get(DT_RELAENT, RELA.size) != RELA.size
                    or (tag == DT_JMPREL and self.dyn.get(DT_PLTREL) != DT_RELA)):
                raise ValueError("Invalid ELF64 RELA table")
            for offset, info, addend in RELA.iter_unpack(self.view(self.dyn[tag], size)):
                symbol = info >> 32
                if symbol >= len(self.symbols):
                    raise ValueError("Invalid RELA symbol index")
                relocations.append((offset, info & 0xffffffff, symbol, addend))
        return relocations
