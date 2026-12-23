# Vegetation and mesh fallback on Odin 3

The [previous tests](object-detail.md) changed the distance at which
vegetation can disappear. These tests keep the outer distance inputs
fixed. They measure two ways to reduce geometry and one way to combine
draws. No test changes the installed driver or clears the cache.

## Test conditions

Use the fixed [entrance views](geometry-visibility.md) in handheld mode.
Use 1536 × 864 input and output, GSR 2 and no dynamic resolution.
Keep the three short vertex pipelines and three vertex lifetime changes.
Warm up for at least 45 seconds. Keep complete 120-frame intervals at
1,050 MHz. Exclude skipped draws, translation, pipeline waits, concurrent
jobs and CPU, memory or I/O pressure above 20%, 1% or 10% respectively.
Calculate FPS from mean frame time. Each table lists settings in test
order. Time is GPU milliseconds per frame. N is the number of intervals.

Count vertex and fragment shader invocations in three separate frames
after each timed setting. The counters include all mesh programs. They
cannot isolate individual trees or measure visible pixels. The two
controls in each scene show how much a fixed view can change with time.

## Simulated grass

Keep reach at 41 and fade start at 0. Use the original renderer for the
control. Change only the [maximum blades per full patch](../../game/mods/graphics/mod.toml)
when the Longshot grass renderer is active. Allow eight seconds for each
change and measure for 32 seconds.

| Renderer and limit | Market ms | FPS | N | Kakariko ms | FPS | N |
|---|---:|---:|---:|---:|---:|---:|
| Original | 45.05 | 18.93 | 4 | 42.24 | 20.30 | 5 |
| Longshot 55 | 45.93 | 18.74 | 4 | 43.08 | 19.91 | 4 |
| Longshot 27 | 45.83 | 18.64 | 4 | 42.95 | 20.02 | 4 |
| Longshot 55 again | — | — | 0 | 43.20 | 19.97 | 4 |
| Original again | 45.90 | 18.62 | 1 | 42.23 | 20.33 | 4 |

With 27 blades instead of 55, mesh vertex invocations decreased from
340,493 to 339,649 in Market and from 472,726 to 462,519 in Kakariko.
The GPU saved 0.10 and 0.13 ms against the first 55-blade sample.
Neither scene showed a clear gain over the original grass renderer.
Pressure excluded the second 55-blade sample in Market.

## Tree and bush detail transitions

Use a private build for this test. In the [detail handler](../../game/mods/detail/src/lib.rs),
scale only the two [level of detail transition ranges](../../game/mods/detail/sites.toml)
at `foliage.lodDistances`. Skip the undergrowth hook for this control.
At each setting change, verify that ornament, shoot leaf, low tree and
low tree shadow inputs stay identical across the handler. All checks
passed. The game applies limits later. No moving camera test confirmed
the final visible distance or the appearance of the transitions.
The standard Tree and bush distance slider changes all these inputs
and cannot reproduce this test.

Allow seven seconds after each change. Measure for 40 seconds per setting.

| Range | Market ms | FPS | N | Kakariko ms | FPS | N |
|---|---:|---:|---:|---:|---:|---:|
| 100% | 45.22 | 18.80 | 5 | 42.15 | 20.44 | 6 |
| 60% | 45.46 | 18.91 | 5 | 42.36 | 20.37 | 5 |
| 150% | 45.40 | 18.80 | 6 | 42.20 | 20.19 | 6 |
| 100% again | 46.18 | 18.48 | 4 | 42.17 | 20.28 | 6 |

| Range | Market vertices | Market fragments | Kakariko vertices | Kakariko fragments |
|---|---:|---:|---:|---:|
| 100% | 338,519 | 602,005 | 452,817 | 1,791,859 |
| 60% | 371,183 | 612,691 | 473,383 | 1,756,212 |
| 150% | 306,222 | 625,096 | 434,970 | 1,847,476 |
| 100% again | 331,815 | 596,287 | 452,020 | 1,800,520 |

Change in mesh invocations at 150% against the first 100% sample

```text
                  decrease | increase
Market    vertex ██████████|       −9.5%
        fragment           |████   +3.8%
Kakariko  vertex       ████|       −3.9%
        fragment           |███    +3.1%
```

In Market, the same comparison added 34,485 vertex invocations in
other programs. This exceeds the decrease of 32,297 in mesh programs.
In Kakariko, both groups used fewer vertex invocations. These samples
do not establish why other programs changed or how much time each
additional fragment took.

## Where the GPU time changed

Use a separate launch with `RX_VK_PASS_TIMING=2`. Each row includes one
complete 600-frame interval per scene. Timestamps add overhead. Compare
rows within this table only. The mesh column includes the mesh compute
stage for the same two leading fallback programs within each scene.
It is part of the fallback column. Graphics passes include other draws.

| Range | Market fallback ms | Mesh ms | Graphics ms | Kakariko fallback ms | Mesh ms | Graphics ms |
|---|---:|---:|---:|---:|---:|---:|
| 100% | 3.375 | 1.313 | 35.796 | 5.931 | 1.735 | 28.824 |
| 60% | 3.517 | 1.439 | 36.117 | 6.023 | 1.750 | 28.740 |
| 150% | 3.225 | 1.185 | 36.196 | 5.866 | 1.709 | 28.847 |

At 150%, fallback time decreased by 0.150 ms in Market and 0.065 ms
in Kakariko. The two measured mesh stages account for 0.128 ms and
0.026 ms of these changes. Graphics pass time increased by 0.400 ms
and 0.023 ms respectively. Even if all other work stayed constant,
these fallback savings alone would give about 0.05 and 0.03 extra FPS
at the original frame times. This estimate assumes that each millisecond
saved on the GPU reduces frame time by the same amount.

## Fallback draw pairs

Use the standard build with original vegetation. Set
`RX_VK_FALLBACK_OVERLAP=0` for both runs. Change only
[`RX_VK_BATCH_FALLBACK`](../../gpu/vk/switches.def) between launches.
Measure for 60 seconds with pass timing and draw queries off.
The [renderer](../../gpu/vk/vk_draw.cpp) counts pairs that it prepares
and then draws in one pass.

| Scene | Pairing | Pairs drawn per frame | Passes per frame | GPU ms | FPS | N |
|---|---|---:|---:|---:|---:|---:|
| Market | Off | — | 164.5 | 45.31 | 18.84 | 8 |
| Market | On | 2.0 | 163.1 | 45.50 | 18.71 | 9 |
| Kakariko | On | 0.0 | 183.7 | 42.39 | 20.05 | 9 |
| Kakariko | Off | — | 183.9 | 42.36 | 20.21 | 9 |

Pairing combined too few draws to show a gain. There was one launch
per condition. Small differences between launches can come from scene
variation. For example, Market had 34 more draws per frame with pairing.

## Decision

Keep the original vegetation and leave pairing off. The transition
test reduced geometry but saved less than 0.2 ms of fallback time in
either view. This does not explain the reported 30 ms difference.
For the next test, compare the same camera position facing toward and
away from the long view. Group graphics time by pass and program.
Check which groups add the most time, then compare their fragment
invocations and depth rejection before changing visibility.
