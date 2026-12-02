"""Emit bounded AArch64 functions as portable C using the guest CPU ABI."""

# C emission adapted from the MIT-licensed EoWRecomp generator.
# Copyright (c) 2026 Peiikai and EoWRecomp contributors. See licenses/EoWRecomp-MIT.txt.

from .lifter import hx
from .switches import computed_target, jump_table


def labels_and_tables(image, entry, end):
    labels, tables = {entry}, {}
    for pc in range(entry, end, 4):
        insn = image.lift(pc)
        if insn.kind in ("b", "bcond") and entry <= insn.target < end:
            labels.add(insn.target)
        elif insn.kind == "br":
            if targets := jump_table(image, pc, entry, end):
                tables[pc] = targets
            elif computed_target(image, pc, entry):
                tables[pc] = "all"
    return labels, tables


def emit_function(image, entry, end):
    labels, tables = labels_and_tables(image, entry, end)
    refs = set()
    # Keep the dispatcher cheap to compile for functions with thousands of labels.
    attr = "__attribute__((optnone, noinline)) " if tables and (end - entry) // 4 > 3000 else ""
    out = [f"{attr}void f_{entry:x}(Cpu *CPU_RESTRICT c) {{", f"    FN_ENTER({hx(entry)});"]
    if tables:
        labels = set(range(entry, end, 4))

    def jump(target):
        if entry <= target < end:
            return f"goto L_{target:x};"
        if not image.in_text(target):
            return f"c->pc = {hx(target)}; __attribute__((musttail)) return rt_dispatch(c);"
        refs.add(target)
        return f"__attribute__((musttail)) return f_{target:x}(c);"

    last = None
    for pc in range(entry, end, 4):
        insn = image.lift(pc)
        if pc in labels:
            out.append(f"L_{pc:x}:;")
        kind, target = insn.kind, insn.target
        if kind in ("op", "trap"):
            statement = insn.code
        elif kind == "b":
            statement = jump(target)
        elif kind == "bcond":
            statement = f"if ({insn.cond}) {{ {jump(target)} }}"
        elif kind == "bl":
            if image.in_text(target):
                refs.add(target)
                statement = f"c->x[30] = {hx(pc + 4)}; f_{target:x}(c);"
            else:
                statement = f"c->x[30] = {hx(pc + 4)}; c->pc = {hx(target)}; rt_dispatch(c);"
        elif kind == "blr":
            statement = f"c->pc = {target}; c->x[30] = {hx(pc + 4)}; rt_dispatch(c);"
        elif kind == "br":
            cases = tables.get(pc)
            if cases:
                if cases != "all":
                    switches = " ".join(f"case {hx(a)}: {jump(a)}" for a in cases)
                    out.append(f"    switch ({target}) {{ {switches} default: break; }}")
                out.append(f"    c->pc = {target}; goto L_dispatch;")
                continue
            statement = f"c->pc = {target}; __attribute__((musttail)) return rt_dispatch(c);"
        elif kind == "ret":
            statement = "return;"
        else:
            raise ValueError(f"Unknown lifted instruction kind {kind}")
        out.append("    " + statement)
        last = kind
    if last not in ("b", "br", "ret", "trap"):
        out.append("    " + jump(end) if end < image.hi else f"    rt_udf(c, {hx(end)});")
    if tables:
        out.append("L_dispatch:")
        cases = " ".join(f"case {hx(pc)}: goto L_{pc:x};" for pc in range(entry, end, 4))
        out.append(f"    switch (c->pc) {{ {cases} default: break; }}")
        out.append("    __attribute__((musttail)) return rt_dispatch(c);")
    out.append("}")
    return out, refs
