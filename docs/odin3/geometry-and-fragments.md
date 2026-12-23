# Geometry and fragment work at the two entrances

On 22 December 2026, the Odin 3 ran more vertex shaders at both
entrances than after the [first camera turn](camera-distance.md).
Total fragment invocations went in opposite directions in the two
scenes. Start the next experiment with geometry work in the three
programs that share vertex code.

## Measurement

Use the installed Longshot renderer and Turnip, the existing cache,
handheld mode, GSR 2 and a 1536 × 864 output. Use the same entrance
and 12-frame camera input as in the camera sweep. Allow 45 seconds
for warmup and at least five seconds for each view to settle.

Use `RX_VK_PASS_TIMING=2` for one complete 600-present timing report
per view. After the report, use `RX_VK_DRAW_STATS` to sample four
individual frames. Leave the buffer dump switch unset. Keep the
timings and the counters separate. They describe the same view at
different times. The profiler affects performance. Use the earlier
sweep for [normal FPS](camera-distance.md#method).

The counters below are arithmetic means per sampled frame. They
include the graphics draws that Longshot queried across multiple
render targets. The GPU timing report can cover a different number
of draws. Counts of fragment shader invocations do not measure unique
screen pixels or the amount of overdraw.

## Full resolution

| Scene | Camera | Vertex invocations | Primitives into clipping | Fragment invocations | Graphics ms/frame |
|---|---|---:|---:|---:|---:|
| Market | Entrance | 1,511,762 | 1,095,496 | 20,454,863 | 39.06 |
| Market | Turned | 838,425 | 666,377 | 21,262,885 | 25.19 |
| Kakariko | Entrance | 1,316,192 | 963,402 | 19,473,542 | 30.16 |
| Kakariko | Turned | 546,854 | 415,434 | 18,422,943 | 13.66 |

```text
Change after the camera turn     Vertex calls      Fragment calls
Market                           −45%              +4%
Kakariko                         −58%              −5%
```

With reverse input, graphics time rose to 41.97 ms in Market and
28.29 ms in Kakariko. The camera did not return to the exact start
view. Use the reverse input as a direction check only.

## Three programs with the same vertex code

Use Market entrance ranks 2, 3 and 7 from the 600-present timing
report. Match program keys between scenes and check that all three
use one vertex code key. In the full-resolution entrance samples,
the programs took 5.27 ms in Market and 4.82 ms in Kakariko. They
accounted for about 3% of the measured vertex invocations and 0.1%
of fragment invocations in each scene. The timings cover whole draws.

At the Kakariko entrance, program 7 took 2.95 ms for six draws per
frame. All four samples gave 21,594 vertex invocations. Fragment
invocations ranged from 172 to 272. After the first Market turn,
program 7 still took 1.17 ms in the timing window. All four subsequent
samples recorded vertex work and zero fragment invocations for it.
This is a reason to investigate work before fragment shading. It
does not show that those draws can safely be removed.

## Resolution check

Repeat both entrance and turned views in separate launches with
`HOS_RES_SCALE=0.75` and `HOS_RES_LOG=1`. Verify 1152 × 648 input
and 1536 × 864 output. Input pixel count fell by 43.75%. Two entrance
programs had identical vertex counts in all eight samples for their
respective scenes.

| Entrance and program | Input | Draws | Vertex invocations | Fragment invocations | GPU ms |
|---|---|---:|---:|---:|---:|
| Market 3 | Full | 21 | 17,837 | 12,397 | 1.962 |
| Market 3 | 75% | 21 | 17,837 | 7,738 | 1.966 |
| Kakariko 7 | Full | 6 | 21,594 | 227 | 2.954 |
| Kakariko 7 | 75% | 6 | 21,594 | 152 | 3.006 |

| Entrance | Three programs, full → 75% (ms) | All graphics, full → 75% (ms) |
|---|---:|---:|
| Market | 5.274 → 5.328 | 39.060 → 36.115 |
| Kakariko | 4.816 → 4.820 | 30.162 → 27.217 |

The three programs are part of the graphics total. Reducing the
resolution saved about 3 ms in graphics overall in each scene.
It gave no measurable saving in these three programs. Some other
draws changed between launches. The test does not isolate a precise
cost per pixel.

All 40 counter captures returned successful queries. The queue
reported CPU pressure during each launch. All ten timing windows
passed the pressure checks at 1050 MHz with no pipeline waits,
shader translation or omitted draws. Each configuration used one
launch per scene. Treat small timing differences as inconclusive.

## Next experiment

Start with Market 3 and Kakariko 7. Compare their shared vertex
shader with a diagnostic variant that keeps the same clip positions,
depth and outputs. Measure vertex memory reads, register spills and
GPU time with the same pipeline creation order and private buffer
size. Check for changes in the image and in the invocation counts.
The [earlier creation-order experiment](pipeline-executables.md)
shows why those controls matter. The current data cannot separate
vertex shader cost from primitive processing, binning or fixed costs
per draw. Do not remove draws on the basis of fragment counts alone.
