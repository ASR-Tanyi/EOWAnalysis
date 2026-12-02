import csv
import io
from collections import Counter
from pathlib import Path
import sqlite3
import struct
import sys
from types import SimpleNamespace
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools"))
from aarch64.lifter import Lifter
from aarch64.listing import WordListing
from aarch64.switches import jump_table
from flow import call_edges, cfg_dot, local_literals, walk
from images import BASE, ROOT, Function, relr_slots
from indexer import SCHEMA, has_labels, reachable_count, select_function, write_graph
from nso import decompress_lz4


class Instructions:
    lo = BASE["main"]

    def __init__(self, *words):
        self.words = words
        self.base = self.lo
        self.fn = Function(self.lo, self.lo + 4 * len(words), "", "FDE")

    def word(self, pc):
        return self.words[(pc - self.lo) // 4]


class AnalysisTests(unittest.TestCase):
    def test_lz4_expands_overlapping_and_extended_matches(self):
        data = b"\x1fA\x01\x00\xff\x01\x50tail!"
        self.assertEqual(decompress_lz4(data, 281), b"A" * 276 + b"tail!")
        for bad in (b"\xf0", b"\x10", b"\x00\x00", b"\x00\x00\x00", b"\x10A\x02\x00"):
            with self.subTest(bad=bad), self.assertRaisesRegex(ValueError, "LZ4"):
                decompress_lz4(bad, 8)

    def test_switch_requires_a_known_index_and_bounded_code_targets(self):
        class SwitchImage(Instructions):
            def __init__(self, index_register, data=(0, 1)):
                super().__init__(0x7100041f, 0x540000e8, 0x100007c8, 0x100000a9,  # CMP, B.HI, ADR, ADR
                                 0x3860690a | (index_register << 16), 0x8b0a0929,  # LDRB, ADD
                                 0xd61f0120, 0xd65f03c0, 0xd65f03c0, 0xd65f03c0)
                self.nso = SimpleNamespace(text=(0, 40), rodata=(0x100, len(data)),
                                           image=struct.pack("<10I", *self.words).ljust(0x100, b"\0") + bytes(data))
                self.lifter = Lifter()

            def in_text(self, pc):
                return self.fn.start <= pc < self.fn.end and pc % 4 == 0

            def function_window(self, pc):
                return self.fn.start, self.fn.end

            def lift(self, pc):
                return self.lifter.lift(self.word(pc), pc)

        valid = SwitchImage(0)
        self.assertEqual(jump_table(valid, valid.base + 24, valid.fn.start, valid.fn.end),
                         [valid.base + 32, valid.base + 36])
        for invalid in (SwitchImage(1), SwitchImage(0, (0, 10))):
            self.assertIsNone(jump_table(invalid, invalid.base + 24, invalid.fn.start, invalid.fn.end))

    def test_standard_library_listing_preserves_unknown_words(self):
        data = struct.pack("<4I", 0x94000002, 0x3860690a, 0xffffffff, 0xd65f03c0)
        self.assertEqual(list(WordListing().disasm_lite(data, 0x1000)), [
            (0x1000, 4, "bl", "#0x1008"), (0x1004, 4, "ldrb", "w10, [x8, x0]"),
            (0x1008, 4, ".word", "0xffffffff"), (0x100c, 4, "ret", "")])

    def test_relr_bitmap_advances_63_slots(self):
        data = bytearray(0x300)
        struct.pack_into("<4Q", data, 0, 0x40, 1 | (1 << 1) | (1 << 3), 3, 0x258)
        self.assertEqual(list(relr_slots(data, 0, 32)), [0x40, 0x48, 0x58, 0x240, 0x258])
        with self.assertRaisesRegex(ValueError, "no base"):
            list(relr_slots(data, 8, 8))

    def test_bl_reaches_an_interior_subroutine_after_a_return(self):
        image = Instructions(0x94000002, 0xd65f03c0, 0xd63f0060, 0xd65f03c0)
        seen, edges, _ = walk(image, image.fn)
        base = image.lo
        self.assertEqual(seen, set(range(base, base + 16, 4)))
        self.assertEqual(list(call_edges(image, image.fn, edges, Counter())), [
            (base, base, "call", base + 8, ""), (base, base + 8, "call-register", None, "x3")])

    def test_literal_pool_is_separate_from_skipped_padding(self):
        image = Instructions(0x18000060, 0x14000003, 0xd503201f, 0x33e425af, 0xd65f03c0)
        seen, _, _ = walk(image, image.fn)
        base = image.lo
        self.assertEqual(seen, {base, base + 4, base + 16})
        self.assertEqual(local_literals(image, image.fn, seen), {base + 12: base})

    def test_call_graph_preserves_sites_and_does_not_follow_extent_fallthrough(self):
        db = sqlite3.connect(":memory:")
        self.addCleanup(db.close)
        db.executescript(SCHEMA)
        root, stub = BASE["main"], BASE["sdk"]
        other, leaf = root + 0x100, stub + 0x100
        db.executemany("INSERT INTO functions VALUES(?,?,?,?,?)", [
            (root, root + 16, "main", "nnMain", "FDE+symbol"), (other, other + 16, "main", "", "FDE"),
            (stub, stub + 16, "sdk", "plt:f", "PLT"), (leaf, leaf + 16, "sdk", "f", "FDE+symbol")])
        db.executemany("INSERT INTO edges VALUES(?,?,?,?,?)", [
            (root, root, "call", stub, ""), (root, root + 4, "call-register", None, "x8"),
            (root, root + 12, "fallthrough", other, ""), (stub, stub + 12, "plt", leaf, "f"),
            (leaf, leaf, "call", root, ""), (other, other, "jump", leaf, "")])
        db.execute("INSERT INTO function_labels VALUES(?,?,?,?)",
                   (leaf, "read_field_10", "inferred", "Loads [x0, #0x10]."))
        self.assertEqual(reachable_count(db, root), 3)
        out = io.StringIO()
        write_graph(db, root, None, out)
        rows = list(csv.DictReader(io.StringIO(out.getvalue()), delimiter="\t"))
        self.assertEqual([r["kind"] for r in rows], ["call", "call-register", "fallthrough", "plt", "call"])
        self.assertEqual((rows[1]["target"], rows[1]["detail"]), ("", "x8"))
        self.assertEqual((rows[3]["caller_depth"], rows[3]["target_name"]), ("1", "read_field_10"))
        self.assertEqual(select_function(db, "sdk:read_field_10")[1].name, "f")
        self.assertEqual(select_function(db, "sdk:f")[1].start, leaf)
        db.execute("DROP TABLE function_labels")
        out = io.StringIO()
        write_graph(db, root, None, out)
        self.assertEqual(list(csv.DictReader(io.StringIO(out.getvalue()), delimiter="\t"))[3]["target_name"], "f")

    def test_cfg_keeps_address_and_name_for_external_edge(self):
        image = Instructions(0x94000008, 0xd65f03c0)
        seen, edges, _ = walk(image, image.fn)
        dest = image.lo + 32
        dot = cfg_dot(image, image.fn, seen, edges, {image.lo: "root_alias", dest: 'callee"alias'})
        self.assertIn('label="root_alias"', dot)
        self.assertIn(f'label="callee\\"alias\\n{dest:#x}"', dot)
        self.assertIn('[label="fallthrough"]', dot)

    @unittest.skipUnless((ROOT / "build/index.sqlite").is_file(), "requires the ExeFS index")
    def test_uploaded_build_has_labels_at_every_function_start(self):
        db = sqlite3.connect((ROOT / "build/index.sqlite").as_uri() + "?mode=ro", uri=True)
        self.addCleanup(db.close)
        if not has_labels(db):
            self.skipTest("requires an index built with names")
        total, missing = db.execute("""SELECT count(*),sum(l.addr IS NULL) FROM functions f
                                       LEFT JOIN function_labels l ON l.addr=f.addr""").fetchone()
        self.assertEqual((total, missing), (323338, 0))
        for selector, rva in (("rtld:rtld_entry", 0), ("main:delete_binary_tree", 0x2362258),
                              ("sdk:thunk_to_init_libc0_110e30", 0x110e30)):
            with self.subTest(selector=selector):
                module, fn = select_function(db, selector)
                self.assertEqual((fn.start - BASE[module], fn.name), (rva, ""))
        self.assertEqual(select_function(db, "main:nnMain")[1].name, "nnMain")
        reason = db.execute("SELECT reason FROM function_labels WHERE addr=?",
                            (BASE["main"] + 0x80a0,)).fetchone()[0]
        self.assertIn("RTTI-backed", reason)
        for rva, label in ((0x35b750, "allocate_with_vptr_3085398_35b750"),
                           (0x345d44, "vtable_3085068_slot_2_345d44")):
            row = db.execute("SELECT name,source FROM function_labels WHERE addr=?",
                             (BASE["main"] + rva,)).fetchone()
            self.assertEqual(row, (label, "inferred"))


if __name__ == "__main__":
    unittest.main()
