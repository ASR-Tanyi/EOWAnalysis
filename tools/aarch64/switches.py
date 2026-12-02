"""Recover bounds-checked AArch64 switch targets from the original bytes."""

# Guard patterns adapted from the MIT-licensed EoWRecomp generator.
# Copyright (c) 2026 Peiikai and EoWRecomp contributors. See licenses/EoWRecomp-MIT.txt.

from .lifter import bits, sext
from .table_values import TableValues


def computed_target(image, branch, entry):
    """Identify a possible table by the BR register's last address operation."""
    target_reg = bits(image.word(branch), 5, 5)
    for pc in range(branch - 4, max(entry, branch - 16 * 4) - 4, -4):
        word = image.word(pc)
        if image.lift(pc).kind != "op":
            break
        if word & 31 == target_reg:
            return word & 0x1f000000 == 0x0b000000 or word & 0x9f000000 == 0x10000000
    return False


def block_start(image, pc, entry):
    start = pc
    while start > entry and pc - start < 12 * 4 and image.lift(start - 4).kind == "op":
        start -= 4
    return start


def compare_limit(word, inclusive):
    if word & 0x7f80001f != 0x7100001f or word & (1 << 22):
        return None
    return bits(word, 10, 12) + inclusive


def copies_of_index(image, start, end, index):
    copies = []
    for pc in range(start, end, 4):
        w = image.word(pc)
        if w & 0x7f800000 in (0x12000000, 0x53000000, 0x13000000):  # AND (imm), UBFM, SBFM
            src = bits(w, 5, 5)
        elif w & 0x7fe0ffe0 == 0x2a0003e0:  # MOV (register)
            src = bits(w, 16, 5)
        else:
            continue
        if src < 31 and w & 31 < 31:
            copies.append({src, w & 31})
    regs = {index}
    while True:
        expanded = regs.union(*(pair for pair in copies if pair & regs))
        if expanded == regs:
            return regs
        regs = expanded


def fallthrough_guard(image, branch, entry):
    for guard in range(branch - 4, max(entry, branch - 16 * 4) - 4, -4):
        word = image.word(guard)
        if word & 0xff000010 == 0x54000000 and bits(word, 0, 4) in (8, 2):  # B.HI / B.HS
            break
        if image.lift(guard).kind in ("b", "bl", "blr", "br", "ret", "trap"):
            return None
    else:
        return None

    for cmp in range(guard - 4, max(entry, guard - 8 * 4) - 4, -4):
        word = image.word(cmp)
        count = compare_limit(word, bits(image.word(guard), 0, 4) == 8)
        if count is not None:
            if not count:
                return None
            start = block_start(image, cmp, entry)
            return start, cmp, count, copies_of_index(image, start, cmp, bits(word, 5, 5))
        if image.lift(cmp).kind != "op":
            break
    return None


def taken_guard(image, branch, entry, end):
    start = block_start(image, branch, entry)
    for guard in range(entry + 4, end, 4):
        word = image.word(guard)
        if word & 0xff000010 != 0x54000000 or bits(word, 0, 4) not in (9, 3):  # B.LS / B.LO
            continue
        if guard + 4 * sext(bits(word, 5, 19), 19) != start:
            continue
        cmp = image.word(guard - 4)
        if count := compare_limit(cmp, bits(word, 0, 4) == 9):
            return start, start, count, {bits(cmp, 5, 5)}
    return None


def table_targets(image, branch, bounds, recipe):
    lo, hi = bounds
    start, seed_at, count, index_regs = recipe
    prefix = TableValues(image)
    # Materialized addresses can be hoisted outside the dispatch block.
    # Replay those definitions from the original function's start.
    for pc in range(lo, start, 4):
        word = image.word(pc)
        if word & 0x1f000000 == 0x10000000 or word & 0xff800000 == 0x91000000:
            prefix.step(word, pc)
    if not prefix.advance(start, seed_at):
        return None

    target_reg = bits(image.word(branch), 5, 5)
    targets = set()
    for index in range(count):
        state = prefix.copy()
        for reg in index_regs:
            state.write(reg, index)
        if not state.advance(seed_at, branch):
            return None
        target = state.read(target_reg)
        if target is None or not lo <= target < hi or not image.in_text(target):
            return None
        targets.add(target)
    return sorted(targets)


def jump_table(image, branch, entry, end):
    lo, hi = image.function_window(branch)
    bounds = min(entry, lo), max(end, hi)
    recipe = fallthrough_guard(image, branch, entry)
    if recipe is not None:
        if targets := table_targets(image, branch, bounds, recipe):
            return targets
    recipe = taken_guard(image, branch, entry, end)
    return table_targets(image, branch, bounds, recipe) if recipe is not None else None
