import unittest

from profiling import vertex_tables


class TestVertexTables(unittest.TestCase):
    def test_complete_periods_and_weighted_masks(self):
        def row(lo, hi, program, mask, n):
            return (f"vk: vertex table ns={lo}..{hi} program={program} binding=2 "
                    f"write=0 mask={mask} builds={n}")

        rows = [row(0, 10, 0, "ffff", 80), row(10, 20, 0, "0001", 2),
                row(10, 20, 1, "0000", 1), row(20, 30, 0, "0004", 1),
                row(30, 40, 0, "ffff", 80)]
        tables, periods = vertex_tables.collect(rows, 5, 35)
        self.assertEqual(len(periods), 2)
        masks, slots, groups, tail, union_empty, stable, writable = vertex_tables.summarize(tables)
        self.assertEqual(masks, {1: 2, 0: 1, 4: 1})
        self.assertEqual(slots, [2, 0, 1] + [0]*13)
        self.assertEqual(groups, [1, 4, 4, 4])
        self.assertEqual((tail, union_empty, stable, writable), (59, 58, 1, 0))
