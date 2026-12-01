"""Build display names from symbols, binary evidence and reviewed aliases."""

from collections import Counter, defaultdict
import re
import shutil
import subprocess
from typing import NamedTuple

import capstone

from flow import branch


class Label(NamedTuple):
    name: str
    source: str
    reason: str


CLASS_INFO_VTABLES = {
    "_ZTVN10__cxxabiv117__class_type_infoE",
    "_ZTVN10__cxxabiv120__si_class_type_infoE",
    "_ZTVN10__cxxabiv121__vmi_class_type_infoE",
}
PURE_VIRTUALS = {"__cxa_pure_virtual", "__cxa_deleted_virtual"}
IMMEDIATE = r"-?(?:0x[0-9a-f]+|\d+)"
MEMORY = re.compile(rf"(\w+), \[(x\d+)(?:, #({IMMEDIATE}))?\]")
CONST = re.compile(rf"([wx]0), (#({IMMEDIATE})|[wx]zr)")
ADD_IMMEDIATE = re.compile(rf"(x\d+), (x\d+), #({IMMEDIATE})")
ADDRESS = re.compile(rf"(x\d+), #({IMMEDIATE})")
MOV_OFFSET = re.compile(r"([wx])([1-9]\d*), #(0x[0-9a-f]+|\d+)")
LOADS = {"ldr", "ldur", "ldrb", "ldurb", "ldrh", "ldurh", "ldrsb", "ldursb",
         "ldrsh", "ldursh", "ldrsw", "ldursw", "ldar", "ldarb", "ldarh"}
STORES = {"str", "stur", "strb", "sturb", "strh", "sturh", "stlr", "stlrb", "stlrh"}
RESULT_REGS = {"w0", "x0", "b0", "h0", "s0", "d0", "q0"}
INPUT_REGS = {"w1", "x1", "b0", "h0", "s0", "d0", "q0"}
SIMPLE_API = re.compile(r"^(nn|nv|android|movie)::(?:(\w+)::)*(~?\w+)$")
API_PREFIX = re.compile(r"^_ZN[KVR]*(2nn|2nv|7android|5movie)([1-9]\d*)([A-Za-z_]\w*)")


def identifier(text):
    return re.sub(r"[^0-9A-Za-z]+", "_", text).strip("_")[:48]


def demangle(symbols):
    """Keep raw names usable on hosts without GNU or LLVM c++filt."""
    command = shutil.which("c++filt")
    keys = sorted({s for s in symbols if s.startswith("_Z")})
    if not command or not keys:
        return {}
    result = subprocess.run([command, "--no-params"], input="\n".join(keys) + "\n",
                            capture_output=True, text=True, check=True)
    return dict(zip(keys, result.stdout.splitlines(), strict=True))


def reviewed_labels(image, functions, annotations):
    module = annotations.get(image.name, {})
    if module.get("build_id") != image.build_id:
        return {}
    stripped = {fn.start - image.base for fn in functions if not fn.name}
    labels = {}
    used = set()
    for key, (name, reason) in module["functions"].items():
        rva = int(key, 16)
        if rva not in stripped or rva in labels or name in used:
            raise ValueError(f"{image.name}:{key}: reviewed alias needs a unique stripped entry")
        if not re.fullmatch(r"[a-z][a-z0-9_]*", name) or not reason.strip():
            raise ValueError(f"{image.name}:{key}: invalid reviewed alias")
        labels[rva] = Label(name, "reviewed", reason)
        used.add(name)
    return {image.base + rva: label for rva, label in labels.items()}


def rtti_types(image, pointers):
    """Recognize class typeinfo via its ABI vtable relocation and .rodata name."""
    low, size = image.nso.rodata
    data = image.nso.image
    classes = {i for i, symbol in enumerate(image.symbols) if symbol[0] in CLASS_INFO_VTABLES}
    types = {}
    for slot, kind, symbol, addend in image.nso.relocs:
        if kind != 257 or symbol not in classes or addend != 16:
            continue
        va = image.base + slot
        name = pointers.get(va + 8, 0) - image.base
        if low <= name < low + size:
            end = data.find(b"\0", name, min(name + 1024, low + size))
            if end != -1:
                encoded = data[name:end].removeprefix(b"*")
                if re.fullmatch(rb"(?:N?[1-9])[0-9A-Za-z_]+", encoded):
                    types[va] = "_ZTS" + encoded.decode("ascii")
    return types


def table_evidence(image, functions, pointers):
    """Associate relocated init/fini entries and RTTI-backed primary vtable slots."""
    types = rtti_types(image, pointers)
    external_virtuals = {image.base + slot for slot, kind, symbol, addend in image.nso.relocs
                         if kind == 257 and addend == 0 and image.symbols[symbol][0] in PURE_VIRTUALS}
    slots_by_method = defaultdict(set)
    vtables = {}
    data_low, data_size = image.nso.data
    for slot, target in pointers.items():
        rva = slot - image.base
        if (target not in types or not data_low + 8 <= rva < data_low + data_size - 8
                or slot - 8 in pointers or image.nso.u64(rva - 8) != 0):
            continue
        point = slot + 8
        entry = point
        # A primary address point follows offset-to-top 0 and a relocated typeinfo
        # pointer. Walk only the contiguous run of relocated virtual entries.
        while entry < image.base + data_low + data_size:
            dest = pointers.get(entry)
            if dest in functions or entry in external_virtuals:
                if dest in functions:
                    slots_by_method[dest].add((types[target], (entry - point) // 8, point))
                    vtables[point] = types[target]
            else:
                break
            entry += 8
    arrays = {}
    for tag, size_tag, name in ((25, 27, "init"), (26, 28, "fini")):
        start = image.base + image.nso.dyn.get(tag, 0)
        for i, slot in enumerate(range(start, start + image.nso.dyn.get(size_tag, 0), 8)):
            if pointers.get(slot) in functions:
                arrays.setdefault(pointers[slot], []).append((name, i))
    return types, vtables, slots_by_method, arrays


def offset_name(offset):
    return f"minus_{-offset:x}" if offset < 0 else f"{offset:x}"


def api_hint(raw, title):
    """Only use SDK/library API families as contextual evidence for callers."""
    if api := SIMPLE_API.fullmatch(title):
        return identifier(title), api[1] + ("_" + title.split("::")[1] if api[2] else "")
    if api := API_PREFIX.match(raw):
        namespace = api[1][1:]
        first = api[3][:int(api[2])]
        return identifier(f"{namespace}_{first}"), f"{namespace}_{first}"
    if re.fullmatch(r"glslc[A-Z]\w+", raw):
        return raw, "glslc"
    return None


class Labeler:
    def __init__(self, image, functions, pointers, annotations):
        self.image = image
        self.functions = {f.start: f for f in functions}
        self.reviewed = reviewed_labels(image, functions, annotations)
        self.pointers = {slot: target for slot, target, _ in pointers}
        self.relocated_slots = {image.base + slot for slot, _, _, _ in image.nso.relocs}
        types, self.vtables, self.methods, self.arrays = table_evidence(image, self.functions, self.pointers)
        self.untyped_vtables = {}
        self.demangled = demangle([*(f.name.removeprefix("plt:") for f in functions if f.name),
                                   *types.values()])
        self.titles = {}
        self.apis = {}
        for fn in functions:
            if fn.name:
                raw = fn.name.removeprefix("plt:")
                title = self.demangled.get(raw, raw)
                self.titles[fn.start] = "plt:" + title if fn.name.startswith("plt:") else title
                if hint := api_hint(raw, title):
                    self.apis[fn.start] = hint
        self.md = capstone.Cs(capstone.CS_ARCH_ARM64, capstone.CS_MODE_ARM)

    def type_name(self, encoded):
        return self.demangled.get(encoded, encoded[4:]).removeprefix("typeinfo name for ")

    def location(self, addr):
        return f"{self.image.name}+{addr - self.image.base:#x}"

    def target_name(self, addr):
        if addr in self.reviewed:
            return self.reviewed[addr].name
        return self.titles.get(addr, self.location(addr))

    def tail_thunk(self, word, site):
        transfer = branch(word, site)
        if transfer and transfer[0] == "jump" and transfer[1] != site and transfer[1] in self.functions:
            target = transfer[1]
            name = self.target_name(target)
            return f"thunk_to_{identifier(name.removeprefix('plt:'))}", f"One unconditional branch to {name}."

    def short_shape(self, fn, seen):
        # Avoid decoding embedded data or inferring a linear effect across branches.
        if len(seen) * 4 != fn.end - fn.start or len(seen) > 9:
            return None
        start = fn.start
        raw = bytes(self.image.nso.image[start - self.image.base:fn.end - self.image.base])
        insns = list(self.md.disasm_lite(raw, start))
        if len(insns) != len(seen):
            return None
        insns = [row for row in insns if row[2] not in ("nop", "bti")]
        if not insns:
            return None
        pc, _, last, operands = insns.pop()
        if last == "b" and not insns:
            return self.tail_thunk(self.image.word(pc), pc)
        code = [(op, args) for _, _, op, args in insns]
        if last == "br":
            return virtual_dispatch(code, operands)
        if last != "ret" or operands not in ("", "x30"):
            return None
        if not code:
            return "return_immediately", "Immediately returns to the caller."
        if len(code) == 1 and (shape := simple_return(*code[0])):
            return shape
        if offset := register_offset(code):
            return f"adjust_pointer_{offset:x}", f"Adds {offset:#x} to x0 and returns."
        return self.address_shape(fn, code) or self.allocated_vptr(fn, code)

    def data_segment(self, addr, size=1):
        rva = addr - self.image.base
        for name in ("data", "bss", "rodata"):
            lo, length = self.image.segments[name]
            if lo <= rva <= lo + length - size:
                return name
        return None

    def vptr_store(self, fn, addr, reg, op, args):
        field = MEMORY.fullmatch(args)
        if op != "str" or not field or field[1] != reg or field[2] not in ("x0", "x1"):
            return None
        if addr in self.vtables:
            name = self.type_name(self.vtables[addr])
            table = f"the RTTI-backed {name} vtable at {self.location(addr)}"
        elif self.untyped_vtable(addr):
            table = f"the likely vtable at {self.location(addr)} with a zero header and relocated code entries"
            self.untyped_vtables.setdefault(addr, fn.start)
        else:
            return None
        return table, field[2], int(field[3] or "0", 0)

    def untyped_vtable(self, addr):
        """Require the primary two-word header and at least two relocated entries."""
        if addr % 8 or self.data_segment(addr - 16, 32) != "data":
            return False
        for off in (8, 16):
            header = addr - off
            if (header in self.pointers or header in self.relocated_slots
                    or self.image.nso.u64(header - self.image.base) != 0):
                return False
        return all(self.pointers.get(slot) in self.functions for slot in (addr, addr + 8))

    def address_shape(self, fn, code):
        if (value := materialized_address(code)) and value[0] == "x0":
            addr = value[1]
            if addr in self.functions:
                name = identifier(self.target_name(addr).removeprefix("plt:"))
                return f"address_of_{name}", f"Returns a pointer to {self.target_name(addr)}."
            if segment := self.data_segment(addr):
                return (f"address_of_{segment}_{addr-self.image.base:x}",
                        f"Returns the address {self.location(addr)} in .{segment}.")
        if len(code) < 3 or not (value := materialized_address(code[:2])):
            return None
        reg, addr = value
        op, args = code[2]
        if len(code) == 3 and (vptr := self.vptr_store(fn, addr, reg, op, args)):
            table, base, offset = vptr
            return f"set_vptr_{addr-self.image.base:x}", f"Stores {table} into [{base}, #{offset:#x}]."
        if len(code) == 3 and reg != "x0" and (op, args) == ("str", f"x0, [{reg}]"):
            if self.data_segment(addr, 8) in ("data", "bss"):
                return f"store_global_{addr-self.image.base:x}", f"Stores x0 in the global slot at {self.location(addr)}."
        if len(code) == 5 and (op, args) == ("str", f"{reg}, [x1]"):
            load, store = code[3:]
            field = MEMORY.fullmatch(load[1])
            if (load[0] == "ldr" and field and field[1] == reg and field[2] == "x0" and field[3]
                    and reg not in ("x0", "x1") and store == ("str", f"{reg}, [x1, #{field[3]}]")
                    and (vptr := self.vptr_store(fn, addr, reg, op, args))):
                return (f"copy_field_with_vptr_{addr-self.image.base:x}",
                        f"Stores {vptr[0]} at [x1] and copies the field at +{field[3]} from x0 to x1.")
        return None

    def allocated_vptr(self, fn, code):
        if (len(code) != 8 or code[:2] != [("stp", "x29, x30, [sp, #-0x10]!"), ("mov", "x29, sp")]
                or code[-1] != ("ldp", "x29, x30, [sp], #0x10")):
            return None
        size = CONST.fullmatch(code[2][1])
        if code[2][0] not in ("mov", "movz") or not size or not size[3] or int(size[3], 0) < 8:
            return None
        if code[3][0] != "bl" or not (target := self.functions.get(int(code[3][1].removeprefix("#"), 0))):
            return None
        if target.name.removeprefix("plt:") not in ("_Znwm", "_Znwj"):
            return None
        addr = materialized_address(code[4:6])
        if addr and addr[0] != "x0" and code[6] == ("str", f"{addr[0]}, [x0]"):
            if vptr := self.vptr_store(fn, addr[1], addr[0], *code[6]):
                return (f"allocate_with_vptr_{addr[1]-self.image.base:x}",
                        f"Allocates {int(size[3], 0):#x} bytes with operator new and stores {vptr[0]} in the first field.")
        return None

    def untyped_method_labels(self):
        entries = defaultdict(list)
        for table, writer in sorted(self.untyped_vtables.items()):
            slot = table
            while self.pointers.get(slot) in self.functions:
                method = self.pointers[slot]
                entries[method].append((table, (slot - table) // 8, writer))
                slot += 8
        for addr, refs in entries.items():
            table, slot, writer = refs[0]
            stem = f"vtable_{table-self.image.base:x}_slot_{slot}" if len(refs) == 1 else "shared_vtable_entry"
            reason = (f"Slot {slot} of the likely vtable at {self.location(table)}, installed by "
                      f"{self.location(writer)}.")
            if len(refs) > 1:
                reason += f" Also referenced by {len(refs) - 1} other vtable slots."
            yield Label(f"{stem}_{addr-self.image.base:x}", "inferred", reason), addr

    def infer(self, fn, seen, edges, switches):
        """Choose the strongest supported alias for one stripped function."""
        source = "inferred"
        if shape := self.short_shape(fn, seen):
            stem, reason = shape
        elif entries := self.arrays.get(fn.start):
            tables = ", ".join(f"DT_{kind.upper()}_ARRAY[{i}]" for kind, i in entries)
            stem, reason = f"{entries[0][0]}_array_callback", f"Relocated function pointer in {tables}."
        elif methods := self.methods.get(fn.start):
            entries = sorted(methods)
            encoded, slot, point = entries[0]
            name = self.type_name(encoded)
            if len({(e, s) for e, s, _ in entries}) == 1:
                stem = f"{identifier(name)}_virtual_{slot}"
                reason = f"RTTI-backed {name} vtable at {self.image.name}+{point-self.image.base:#x} has this entry in slot {slot}."
            else:
                stem = "shared_vtable_entry"
                reason = f"Referenced from {len(entries)} RTTI-backed vtable entries, including {name} slot {slot}."
        elif api := self.api_context(fn, edges):
            stem, reason = api
        else:
            stem, reason = flow_shape(fn, edges, switches)
            source = "structure"
        return Label(f"{stem}_{fn.start - self.image.base:x}", source, reason)

    def label(self, fn, seen, edges, switches):
        if fn.name:
            source = "Verified PLT import" if fn.evidence == "PLT" else "Dynamic function symbol"
            return Label(self.titles[fn.start], "symbol", f"{source} {fn.name.removeprefix('plt:')}.")
        return self.reviewed.get(fn.start) or self.infer(fn, seen, edges, switches)

    def api_context(self, fn, edges):
        apis = {target: self.apis[target] for _, kind, target in edges
                if kind in ("call", "jump") and target != fn.start and target in self.apis}
        if not apis:
            return None
        anchors = [(addr, *apis[addr]) for addr in sorted(apis)]
        families = Counter(family for _, _, family in anchors)
        family, count = min(families.items(), key=lambda pair: (-pair[1], pair[0]))
        relevant = [(addr, method) for addr, method, group in anchors if group == family]
        names = list(dict.fromkeys(self.target_name(addr).removeprefix("plt:") for addr, _ in relevant))
        method = relevant[0][1] if count == 1 else family
        return "uses_" + method, "Directly reaches " + ", ".join(names[:3]) + (" and others." if len(names) > 3 else ".")


def materialized_address(code):
    """Recognize ADR or an adjacent ADRP/ADD that produces one address."""
    if len(code) == 1 and code[0][0] == "adr" and (adr := ADDRESS.fullmatch(code[0][1])):
        return adr[1], int(adr[2], 0)
    if len(code) == 2 and code[0][0] == "adrp" and code[1][0] == "add":
        adr = ADDRESS.fullmatch(code[0][1])
        add = ADD_IMMEDIATE.fullmatch(code[1][1])
        if adr and add and adr[1] == add[1] == add[2]:
            return adr[1], int(adr[2], 0) + int(add[3], 0)
    return None


def register_offset(code):
    if len(code) != 2 or code[0][0] not in ("mov", "movz"):
        return None
    args = MOV_OFFSET.fullmatch(code[0][1])
    if args and code[1] == ("add", f"x0, x0, x{args[2]}"):
        return int(args[3], 0)
    return None


def simple_return(op, args):
    if op == "svc":
        return f"svc_{int(args.removeprefix('#'), 0):02x}", f"Executes svc {args} and returns."
    if op in ("mov", "movz", "movn") and (constant := CONST.fullmatch(args)):
        register, _, value = constant.groups()
        value = int(value, 0) if value else 0
        if op == "movn":
            value = (~value) & ((1 << (32 if register == "w0" else 64)) - 1)
        return f"return_{offset_name(value)}", f"Sets {register} to {value:#x} and returns."
    if field := MEMORY.fullmatch(args):
        reg, base, offset = field.groups()
        if base == "x0":
            offset = int(offset or "0", 0)
            name = offset_name(offset)
            if op in LOADS and reg in RESULT_REGS:
                return f"get_field_{name}", f"Loads [x0, #{offset:#x}] into {reg} with {op} and returns."
            if op in STORES and reg in INPUT_REGS:
                return f"set_field_{name}", f"Stores {reg} into [x0, #{offset:#x}] with {op} and returns."
            if op in STORES and reg in ("wzr", "xzr"):
                return f"clear_field_{name}", f"Stores zero into [x0, #{offset:#x}] with {op} and returns."
    if op in ("add", "sub") and (add := ADD_IMMEDIATE.fullmatch(args)) and add[1] == add[2] == "x0":
        offset = int(add[3], 0) * (-1 if op == "sub" else 1)
        return f"adjust_pointer_{offset_name(offset)}", f"Adjusts x0 by {offset:+#x} and returns."
    return None


def virtual_dispatch(code, target):
    if len(code) != 2 or any(op != "ldr" for op, _ in code):
        return None
    vptr, method = (MEMORY.fullmatch(args) for _, args in code)
    if vptr and method and vptr[2] == "x0" and not vptr[3] and method[2] == vptr[1] and target == method[1]:
        offset = int(method[3] or "0", 0)
        return (f"dispatch_vtable_{offset_name(offset)}",
                f"Loads a table from [x0], loads its entry at byte offset {offset:#x}, and branches through {target}.")
    return None


def flow_shape(fn, edges, switches):
    counts = Counter(kind for _, kind, _ in edges)
    outgoing_jumps = sum(kind in ("jump", "conditional", "switch") and target is not None
                         and not fn.start <= target < fn.end
                         for _, kind, target in edges)
    if switches:
        stem = "switch_dispatch"
    elif any(kind == "call" and target == fn.start for _, kind, target in edges):
        stem = "recursive_function"
    elif counts["jump-register"]:
        stem = "indirect_branch"
    elif counts["call-register"]:
        stem = "indirect_call"
    elif counts["call"]:
        stem = "multi_call" if counts["call"] > 1 else "single_call"
    elif outgoing_jumps:
        stem = "external_branch"
    elif counts["fallthrough"]:
        stem = "extent_fallthrough"
    elif counts["trap"] and not counts["return"]:
        stem = "trap_path"
    else:
        stem = "branching_leaf" if counts["conditional"] else "leaf_function"
    parts = ((counts["call"], "direct call"), (counts["call-register"], "register call"),
             (outgoing_jumps, "external branch"), (counts["jump-register"], "register branch"),
             (len(switches), "switch site"), (counts["conditional"], "conditional branch"),
             (counts["return"], "return"), (counts["trap"], "trap"),
             (counts["fallthrough"], "extent fallthrough"))
    evidence = ", ".join(f"{n} {label}{'' if n == 1 else 'es' if label.endswith('branch') else 's'}"
                         for n, label in parts if n)
    return stem, f"Recovered control flow has {evidence}." if evidence else "No classified transfer in the recovered extent."
