# Camera direction and GPU time on Odin 3

On 22 December 2026, turning the camera at the Market and Kakariko
entrances changed GPU time by 15 to 17 ms per frame in the first step.
The character stayed at the entrance. The test did not measure object
distance or confirm the exact castle sightline.

## Method

Use the installed Longshot renderer with Turnip, the installed cache, handheld mode,
1536 × 864, Snapdragon GSR 2 and dynamic resolution off. The installed
Longshot renderer did not contain the [early preparation switch for
short vertex pipelines](market-short-preparation.md). Compare views
within each launch. Do not compare these FPS figures with 18.50 FPS
from the other build.

Start with the child character at each map entrance. After 45 seconds
of warmup and a check for pipeline waits and shader translation, record the initial view.
Move the right stick to X = 1, Y = 0 for 12 input frames per step.
Allow 3 seconds for the camera to settle before each 16-second sample.
No movement input was sent. The view numbers specify input steps,
not angles in degrees.

The queue reported pressure during both launches. Keep only complete
120-frame intervals inside each sample at 1050 MHz. Reject intervals
with skipped draws, pipeline waits, shader translation, other jobs,
CPU pressure above 20%, memory pressure above 1% or I/O pressure
above 10%. Calculate FPS from the mean frame time of retained frames.

| Scene | View | Intervals | Draws/frame | GPU ms | Frame ms | Main CPU ms | FPS |
|---|---|---:|---:|---:|---:|---:|---:|
| Market | Start | 2 | 2547 | 47.90 | 55.93 | 9.59 | 17.88 |
| Market | Step 1 | 3 | 1437 | 32.67 | 40.37 | 8.76 | 24.77 |
| Market | Step 8 | 1 | 2552 | 54.50 | 63.61 | 11.38 | 15.72 |
| Kakariko | Start | 1 | 2268 | 43.40 | 50.65 | 8.66 | 19.74 |
| Kakariko | Step 1 | 3 | 791 | 26.33 | 31.44 | 7.29 | 31.81 |
| Kakariko | Step 2 | 2 | 558 | 23.35 | 29.03 | 6.95 | 34.45 |
| Kakariko | Step 8 | 2 | 2094 | 41.50 | 48.38 | 8.65 | 20.67 |

The decrease in GPU time accounts for 98% of the frame-time difference
in Market and 89% in Kakariko. CPU and GPU work overlap. Market went
from 165 to 236 passes per frame while GPU time fell. Two Market
views with similar draw counts differed by 6.6 ms on the GPU. Neither
pass count nor draw count alone predicts frame time. Several views
have only one clean interval. Use the results to select experiments.

## Separate GPU profiles

Set `RX_VK_PASS_TIMING=2` for one more launch per scene. Keep a complete
600-present report after the camera settles. Use the same first input
step. The timestamps serialize some GPU work. Use these results to
rank costs. Do not mix them with normal frame times. A reverse input
did not return to the exact original draw count in Market. Compare only
the start and first turn for the breakdown.

| Work (ms/frame) | Market start | Market turn | Kakariko start | Kakariko turn |
|---|---:|---:|---:|---:|
| Graphics passes | 39.19 | 25.39 | 30.19 | 13.62 |
| Compute dispatches | 8.18 | 5.31 | 9.34 | 6.09 |
| Mesh fallback | 3.35 | 1.59 | 5.91 | 3.28 |
| GSR 2 | 1.12 | 1.16 | 1.20 | 1.20 |
| All timed work | 54.77 | 36.39 | 49.69 | 26.94 |

Graphics accounted for 75% of the difference in Market and 73% in Kakariko. The 25 most
expensive spans included 26.27 ms of full-resolution colour and depth
passes at the start and 17.21 ms after the turn. Top lists omit smaller
entries. The figures include the draws in those passes.

### Market graphics programs

Rank by the first 600-frame Market report. Track the same program keys
after the turn. The ranks differ from the [previous profile](market.md#which-draws-to-investigate).
Two earlier on-device surveys matched the same compiled vertex code
to current ranks 2, 3 and 7. The surveys do not establish which
stage limits a draw.

| Current rank | Start (ms) | Turn (ms) |
|---|---:|---:|
| 1 | 2.237 | 1.270 |
| 2 | 2.036 | ≤0.262 |
| 3 | 2.029 | 0.261 |
| 6 | 1.249 | ≤0.262 |
| 7 | 1.239 | 0.910 |

Programs 2 and 6 fell outside the top 20 after the turn. Use the
last reported cost plus a rounding margin as an upper bound. Ranks
2, 3 and 6 together cost 5.31 ms at the start and at most 0.79 ms
after the turn. These are whole draws. The difference is not a forecast
of recoverable time.

## First candidate for both scenes

Use the programs ranked 2, 3 and 7 in this Market run. They contain
the shared vertex code identified in the two earlier surveys.
Their combined GPU times in the new profiles were as follows.

```text
Market     start   █████████████████████  5.30 ms
           turn    ██████                ≤1.44 ms
Kakariko   start   ████████████████████   4.89 ms
           turn    ██                    ≤0.33 ms
```

Kakariko's largest program was Market rank 7. It took 3.03 ms in
only six draws. It fell below the top 20 after the turn and returned
to 2.58 ms after reverse input. Rank 1 in Market took 2.25 ms for
934 draws in the village. Draws vary widely in cost.

For the next test, count vertex and fragment shader invocations for
the three programs at both entrances. Check support for pipeline
statistics queries first. If unavailable, repeat the two camera views
at a lower internal resolution and compare the same programs at similar
draw counts. Keep visibility and depth draws active. The current test
cannot separate geometry, pixel coverage, overdraw and visibility.

## Castle Market on 4.3.0

Odin 3, 1536 × 864, GSR 2, 1,050 MHz. Use the [five programs and memory
limits](vegetation-mesh.md#two-normal-vertex-programs). In one launch, keep
the character at the entrance. Test Auto, then 75%, turn for 12 input
frames, then test 75% and Auto. Each sample lasted 42 seconds.

| Tree and bush distance | Entrance GPU ms / FPS | Turn GPU ms / FPS | Difference |
|---|---:|---:|---:|
| Auto | 48.85 / 15.20 | 31.01 / 21.50 | 17.84 ms |
| 75% | 45.42 / 16.07 | 30.42 / 22.22 | 15.00 ms |

On Auto, draws fell from 2,702 to 1,383. A separate profile showed
why the turn helped. Vertex calls fell from 1.66 to 0.91 million.
Fragment calls rose from 20.61 to 21.55 million. Four counter frames
per view cannot identify individual objects or measure depth rejection.

| GPU ms per frame, Auto | Entrance | Turn |
|---|---:|---:|
| Graphics passes | 36.42 | 23.40 |
| Compute | 7.97 | 5.37 |
| Mesh fallback | 3.31 | 1.85 |
| GSR 2 | 1.18 | 1.18 |

Within graphics, draws with colour writes and no depth writes fell
from 27.59 to 17.18 ms. The five selected programs and short variants
accounted for 4.74 ms of that drop. Depth writes without colour writes
fell from 5.45 to 2.86 ms. These are whole draw times. The profiler
adds overhead. Do not add these times to the pass totals.

One more launch with `RX_VK_VRS=2x2_3d` gave 47.44 ms / 15.81 FPS at
the entrance on Auto and 44.22 ms / 16.40 FPS at 75%. Draw counts
differed between launches. This setting can reduce fine surface detail.
We did not check image quality. The memory guard stopped one profiling
attempt and one VRS attempt before measurement.
