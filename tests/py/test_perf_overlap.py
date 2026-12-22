import unittest

from profiling import overlap


def log(end=600):
    for i in range(5):
        yield f"[host] vk: {end - 480 + 120*i} presents, 14.0 fps; a frame: {2500+i} draws (0 skipped)"
        yield "vk: host time in GPU resource waits: 89.00 ms a frame"
        yield f"vk: GPU time {58+i}.0 ms a frame (the longest submission 20.0 ms)"
    yield "vk: the render thread (600 presents, 71.00 ms a frame): its jobs 40.00 ms a frame"
    yield ("vk: frame overlap (600 presents): the GPU between recordings, ms a frame, idle + in the next one's "
           "uploads: up to a frame's first recording with a draw 6.00 + 0.01 (the window's copy is in the idle), "
           "after it 5.00 + 0.02")


class TestPerfOverlap(unittest.TestCase):
    def test_means_and_separate_gaps(self):
        self.assertEqual(list(overlap.windows(log())), [(600, 2502, 71, 60, 6, 5)])

    def test_missing_counters_do_not_carry_over(self):
        for index in (0, 5, -2, -1):
            lines = list(log())
            del lines[index]
            self.assertEqual(list(overlap.windows(lines + list(log(1200)))), [(1200, 2502, 71, 60, 6, 5)])

    def test_truncated_log(self):
        self.assertEqual(list(overlap.windows(list(log())[3:])), [])
