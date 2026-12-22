"""Read the renderer's GPU timestamps in complete windows of 600 presents.

The first gap includes the window copy. Later gaps occur between recordings.
GPU % is the ratio of timestamp time to frame time, not a hardware counter.
The counters are read separately and can cover slightly different frames.
"""
import re
from statistics import mean


def windows(lines):
    """Match five consecutive 120-present reports to the render and overlap lines."""
    samples = {}
    end = frame = None
    for line in lines:
        if m := re.search(r"vk: (\d+) presents, [\d.]+ fps; a frame: (\d+) draws", line):
            end, draws = map(int, m.groups())
            frame = None
            if end % 600 == 120:
                samples.clear()
            samples[end] = (draws, None)
        elif end is None:
            continue
        elif m := re.search(r"vk: GPU time ([\d.]+) ms a frame", line):
            samples[end] = (samples[end][0], float(m[1]))
        elif m := re.search(r"vk: the render thread \(600 presents, ([\d.]+) ms a frame", line):
            frame = float(m[1])
        elif "vk: frame overlap (600 presents)" in line:
            gaps = re.search(r"first recording with a draw ([\d.]+) \+ [\d.]+ .*?after it ([\d.]+) \+", line)
            if gaps and frame and end % 600 == 0 and list(samples) == list(range(end - 480, end + 1, 120)):
                counts, times = zip(*samples.values())
                if None not in times:
                    yield end, mean(counts), frame, mean(times), float(gaps[1]), float(gaps[2])
            samples.clear()
            end = None


def run(path):
    with open(path, encoding="utf-8", errors="replace") as log:
        rows = list(windows(log))
    if not rows:
        raise SystemExit("No complete 600-present windows with GPU and overlap timings.")
    print("    End   Draws    FPS  Frame ms  GPU ms   GPU %  First gap ms  Later gaps ms")
    for end, draws, frame, gpu, first, later in rows:
        print(f"{end:7} {draws:7.1f} {1000/frame:6.2f} {frame:9.2f} {gpu:7.2f} {100*gpu/frame:7.1f}"
              f" {first:13.2f} {later:14.2f}")
