# Geometry and visibility on Odin 3

## What the 30.84 ms means

The earlier Game Mode session in Market had four 120-frame intervals
with 1,200 to 1,299 draws and six with 2,100 to 2,799 draws. Their mean
GPU times were 31.43 and 62.27 ms. The two groups averaged 1,237 and
2,359 draws. This session used the earlier direct launch settings.
It did not record camera position, GPU frequency per frame or GPU
time per pass. The difference is a symptom. The controlled measurements
below have their own baselines.

## Camera test

Use the [entrance views](camera-distance.md) on Odin 3 with Turnip,
the existing cache, fixed 1536 × 864 input and output, GSR 2 and
dynamic resolution off. Keep the character still. After at least
45 seconds of warm-up, sample the entrance, then apply full right
stick input for 12 frames. Allow five seconds for each view to settle.
Reverse the input to check whether the cost returns. Reverse input does
not reproduce the exact start angle.

Use one complete 600-present timing report per view. The GPU clock
samples were 1,050 MHz. All six reports passed the pressure checks
with no pipeline waits, skipped draws, shader translation or missing
spans. The log confirmed three prepared pipeline hits and three vertex
modules with [shorter read lifetimes](vertex-read-lifetime.md) per launch.
The timestamps serialize work. Compare the costs within these runs only.

| Timed work, ms/frame | Market entrance | Turn | Difference | Kakariko entrance | Turn | Difference |
|---|---:|---:|---:|---:|---:|---:|
| Graphics passes | 35.55 | 23.67 | +11.89 | 28.93 | 15.01 | +13.92 |
| Compute dispatches | 8.16 | 5.28 | +2.88 | 9.33 | 6.14 | +3.19 |
| Mesh fallback | 3.37 | 1.66 | +1.71 | 5.92 | 3.21 | +2.71 |
| GSR 2 | 1.14 | 1.19 | −0.05 | 1.21 | 1.20 | +0.01 |
| All timed work | 51.16 | 34.76 | +16.40 | 48.41 | 28.29 | +20.12 |

Totals include other spans and gaps. After reverse input the totals
rose to 52.13 ms in Market and 45.73 ms in Kakariko.

```text
Added work when looking into the scene      One block ≈ 1 ms
Market     graphics ████████████   compute ███   fallback ██
Kakariko   graphics ██████████████ compute ███   fallback ███
```

## Geometry counters

Take four separate pipeline statistics samples after each timing window.
Leave buffer dumps off. The counters cover multiple render targets.
The timing and counter samples do not come from the same frames.

| Per frame | Market entrance | Turn | Kakariko entrance | Turn |
|---|---:|---:|---:|---:|
| Vertex invocations | 1,498,450 | 830,758 | 1,317,576 | 578,069 |
| Primitives into clipping | 1,088,939 | 660,294 | 961,221 | 447,509 |
| Primitives out of clipping | 1,008,006 | 516,696 | 864,358 | 344,909 |
| Fragment invocations | 20,398,430 | 21,469,193 | 19,429,528 | 18,445,650 |

The entrances added 668,000 and 740,000 vertex invocations. In both
scenes the number of primitives out of clipping rose by about half
a million. A primitive that leaves clipping can still fail depth or
coverage tests. Fragment invocations do not count unique screen pixels.
The [resolution test](geometry-and-fragments.md) also found little
change in the three shared vertex programs when input pixel count fell.

## Which passes cost more

A temporary renderer recorded all pass and program timing groups and
the individual draw counters before aggregation. It used the same
shader settings. All four timing windows passed the same checks.
Use these measurements separately from the first launch.

| GPU ms/frame | Market entrance | Turn | Kakariko entrance | Turn |
|---|---:|---:|---:|---:|
| All graphics passes | 35.53 | 23.50 | 29.09 | 15.28 |
| 1536 × 864, one colour attachment and depth | 28.45 | 17.13 | 23.59 | 10.40 |
| Draws with the highest-cost shared vertex code | 5.01 | 1.90 | 4.47 | 1.29 |
| Three previously optimized programs in that group | 4.45 | 1.74 | 3.93 | 1.29 |

The full-size colour and depth passes explain 94% of the graphics
increase in Market and 96% in Kakariko. These passes include depth work
with colour writes disabled. The program rows measure whole draws and
overlap the pass rows. Group programs by their recorded vertex code
and rank by the change in time between views. The same group ranks
first in both scenes. It accounts for about 3.1 ms of the difference
in each scene. This is the change in workload, not an expected saving.

## Repeated geometry

For four additional frames per view, compare direct indexed draws within
each frame. Match the index buffer, index type, topology, draw range,
base vertex, instance range, vertex buffer bindings, sizes, strides,
attachment views and program. Count each match after the first.
Exclude indirect and mesh draws from this matching step.

| Mean draws/frame | Market entrance | Turn | Kakariko entrance | Turn |
|---|---:|---:|---:|---:|
| Graphics queries | 2,396 | 1,213 | 2,216 | 731 |
| Vertex work with zero fragment invocations | 1,738 | 830 | 1,581 | 416 |
| Of those, with an occlusion query assigned | 1,080 | 473 | 936 | 172 |
| Of those, with depth attachment and depth writes enabled | 1,228 | 639 | 1,221 | 311 |
| Repeated input ranges, target and program | 554 | 299 | 722 | 244 |
| Repeats with no fragments | 420 | 182 | 569 | 154 |
| Repeats with no fragments and none of the flags below | 13 | 6 | 72 | 26 |

The last filter excludes depth writes, stencil tests, known shader memory
writes and assigned occlusion queries. Categories overlap. A zero fragment
count does not exclude depth or visibility work. Equal inputs in this test
do not establish equal transforms, constants, buffer contents or draw state.

### A specific Kakariko candidate

One of the three optimized programs took 2.334 ms/frame for six draws
at the entrance. The four samples averaged 21,594 vertex invocations
and 237 fragment invocations. Five draws used matching ranges with
3,995 vertex invocations and 1,365 primitives into clipping each.
The output counts included 674, 1,346 and 1,365. Only one of the
five had fragment invocations in each sample. After the turn the
program took 1.111 ms/frame for two draws. Both had zero fragment
invocations in the samples.

Check per-instance transforms and bounds before vertex work for these
draws. The different clipping results show why a renderer cannot safely
discard the repeats on the basis of range matches alone. No draw was
removed in this test.

## What the visibility checks save

Run the installed renderer with pass timing and draw statistics off.
Enable aggregate occlusion logging. Measure each view for 34 seconds
at 1,050 MHz. Keep complete 120-frame intervals with no omitted draws,
pipeline waits, translation or concurrent jobs. Reject CPU, memory
or I/O pressure above 20%, 1% or 10% respectively. Each configuration
has one launch per scene. Intervals within the same launch are correlated.

| Scene and occlusion mode | Clean intervals, entrance / turn | Entrance draws | Entrance GPU ms | Entrance FPS | Turn GPU ms | Turn FPS |
|---|---:|---:|---:|---:|---:|---:|
| Market, default | 4 / 2 | 2,543 | 44.98 | 19.09 | 29.80 | 26.69 |
| Market, also query colour draws | 3 / 6 | 2,476 | 58.40 | 14.38 | 31.62 | 25.22 |
| Market, assume visible | 3 / 5 | 2,937 | 49.40 | 16.68 | 32.82 | 24.11 |
| Kakariko, default | 5 / 9 | 2,269 | 42.42 | 19.82 | 25.31 | 32.93 |
| Kakariko, also query colour draws | 3 / 8 | 2,219 | 51.93 | 16.37 | 25.49 | 32.57 |
| Kakariko, assume visible | 4 / 4 | 2,642 | 46.40 | 18.36 | 24.70 | 33.46 |

The [default query path](../../gpu/vk/vk_replay.cpp) counts depth-only
runs. With `RX_VK_OCC_QUERIES=0`, the game receives a visible result
for every report. This added about 395 draws and 4.43 ms at the Market
entrance and 373 draws and 3.98 ms at Kakariko. These are net costs.
With `RX_VK_OCC_QUERIES=2`, the renderer also counted colour runs.
That reduced entrance draws by about 67 and 50 but increased GPU time
by 13.43 and 9.51 ms. The two test settings change the work submitted
by the game. Neither isolates the cost of a single query.

Keep the default. The turn is a less precise comparison across launches
because the same stick input can give different final views. For example,
the turned Market view had 1,569 draws with the default and 1,329 with
colour queries. Compare entrance views first.

## Can the previous Game Mode settings reproduce 30.84 ms?

The launch with the original direct-start options stopped before
measurement when available RAM fell to 267 MiB. The test safeguard
stopped the isolated game process. The previous player log also
recorded 611 MiB available near the transition into Market. This does
not establish memory pressure as the cause of the earlier slowdown.

Retry with the old shader settings and the current memory controls
(`RX_VK_CAP_READY=0`, `RX_VK_CAP_ARENA_MB=0`, `MALLOC_ARENA_MAX=2`).
The log confirmed zero prepared pipeline hits and zero read lifetime
changes. Four clean entrance intervals gave 48.05 ms GPU time at
17.68 FPS. Five turned intervals gave 32.14 ms at 25.03 FPS.
The difference was 15.91 ms. This comparison changes several settings.

The default test with the optimized renderer measured a 15.18 ms
increase in Market and 17.11 ms in Kakariko. Neither test reproduced
the 30.84 ms from the player session. Do not assign the remaining
difference to a specific pass. For the next player run, record the
exact camera positions, GPU clocks and available RAM alongside the
frame timings. Check the same sightlines after warm-up and immediately
after entry to separate sustained rendering cost from a transition.

## Castle Market on 4.3.0

Keep Object detail distance on Auto. At the [entrance](camera-distance.md#castle-market-on-430),
the five selected programs used 59,002 vertex calls on Auto, 58,817 at
75%, 66,149 at 200% and 59,146 on Auto again. At 200%, graphics time
rose by 5 ms. The counters cannot identify individual buildings.

About half of 1,000 occlusion reports per frame already returned zero.
The diagnostic switch `RX_VK_OCC_MIN_SAMPLES` treats smaller precise
depth-only results as zero. It affects later visibility decisions.
It cannot save the work to draw the test geometry itself.

| Minimum samples | Draws/frame | GPU ms | FPS | Mean RSS / GPU allocation, MiB |
|---|---:|---:|---:|---:|
| Off | 2,624 | 48.28 | 15.49 | 5745 / 5409 |
| 4 | 2,606 | 47.66 | 15.66 | 5698 / 5403 |
| 16 | 2,545 | 46.78 | 15.89 | 5701 / 5406 |
| 64 | 2,398 | 44.46 | 16.56 | 5696 / 5377 |

Two private runs used opposite orders, 45 seconds per setting and a
64 MiB render target pool. Separate branch launches confirmed the GPU
gain but used 111 MiB more RSS at 16 and 23 MiB more at 64. Memory
use can vary between launches.

**Leave the switch off for full detail.** At 64, 1.03% of pixels in 1280 × 720
captures changed repeatedly, versus 0.009% in the control. At 16 the
figure was 0.033%. A fixed camera cannot rule out missing objects or
sudden changes in motion. Rendering stayed at 1536 × 864 with GSR 2.

## Early rejection with shorter tree and bush distance

Use [test B](market-long-view.md#what-saved-gpu-time) with VRS off.
For the fastest tested combination in child Market, use
[Auto (Market 60%)](market-long-view.md#kakariko-village-artefacts)
and `RX_VK_OCC_MIN_SAMPLES=64`. Keep Object detail distance on Auto.
The cutoff now applies only in child Market.
A precise depth test with fewer than `RX_VK_OCC_MIN_SAMPLES` samples
reports zero. The game can then omit the object before vertex work
one or two frames later. The bounding box still needs a depth test.

| Tree and bush distance | Minimum samples | GPU ms | FPS | Peak RSS / GPU allocation, MiB |
|---|---:|---:|---:|---:|
| Auto | Off | 48.28 | 17.55 | 5671 / 5293 |
| 60% | Off | 43.96 | 19.42 | 5624 / 5233 |
| 60% | 48 | 41.13 | 20.58 | 5646 / 5233 |
| 60% | 64 | 40.68 | 20.92 | 5644 / 5137 |

One private launch tested Auto, 64, 48, 60% without rejection, then
Auto. Use 3–5 clean 120-frame intervals per step. Average both Auto
controls. Use the highest memory readings in the timing windows.
The two memory measures overlap.

At 64, the combined change saved 15.7% of GPU time. Rejection alone
saved 7.5% at 60%. Separate branch launches gave 48.53 → 40.53 ms.
Peak RSS varied there (5678 → 5697 MiB). Several launches stopped
before measurement. A fixed memory limit is not guaranteed.

In a separate counter run, vertex calls fell from 1.53 million on Auto
to 1.35 million at 60% and 1.25 million at 60% with 64 samples.
Fragment calls changed by about 1%. Each step had three counter frames.
At 32 and 48, vertex counts were within or above the 60% control range.

**Check nearby objects in Market.** A small visible part of a nearby object can
also disappear. In a separate fixed-camera check with smaller textures,
0.033–0.044% of pixels changed at 64 versus 0.013% with the cutoff off.
Compare four captures with the groups immediately before and after.
Count differences above 32/255 in any RGB channel in every comparison.
Exclude pixels where the controls also differed. This short test does
not cover motion or rule out the larger changes seen earlier.
