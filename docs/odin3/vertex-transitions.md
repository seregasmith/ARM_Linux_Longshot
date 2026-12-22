# Short vertex pipelines outside Market and during camera turns

## Findings

The [short variant](market.md#short-vertex-pipeline-for-empty-tables) reduces
work in stationary Market. The earlier synchronous build could stop the
recording thread on first use.
The current experiment queues the build and keeps the original pipeline available.

We tested the Adreno 830 with Turnip Mesa 27.0.0-devel. The handheld preset,
Snapdragon GSR 2 and 1536 × 864 game picture stayed the same. Dynamic
resolution and frame generation stayed off. We used private profiles and
the device job queue. The installed player renderer and settings stayed
in place. A memory monitor stopped the private game after four consecutive
half-second samples below 450 MiB available.

## Market stutters

The player's log recorded 33 short pipeline builds. The first 120-present
interval with substantial scene work ended at present 1920 and included
19 builds. Another interval ending at 3120 averaged 12.8 FPS with no new
short pipeline. The frame CSV predated the session. The log cannot assign
the player's individual hitches to a cause.

We used a temporary test renderer to time the synchronous part of
`short_vertex_pipeline` with the steady clock. We recorded the start,
the point immediately before `build_graphics` and the end after module
destruction. We compared the timestamps with the frame trace on the
handheld. This test kept the usual pipeline loading policy. It disabled
the capture arena and capture preparation and limited allocator arenas
as in the [range test](market.md#stationary-market-range-test).

After the child arrived in Market, we moved the right stick at X = 0.42
for 240 frames and X = −0.42 for 240 frames, with Y = 0. We repeated
the sequence in the same process. Each sample covered 35 seconds.

| Frame time (ms) | Short setup inside frame (ms) | Preparation (ms) | Pipeline build and module release (ms) |
|---:|---:|---:|---:|
| 922.98 | 854.58 | 6.82 | 847.76 |
| 723.10 | 700.42 | 3.71 | 696.71 |
| 230.38 | 0 | 0 | 0 |

The first sample had seven frames over 100 ms. The second had none,
no new short builds and a maximum frame time of 92.04 ms. Both samples
reported zero pipeline waits in the standard frame counter. That counter
misses the synchronous build inside the draw. The 230 ms frame reported
190 ms of main-thread blocking. This does not identify what blocked it.

CPU pressure exceeded 20% during both turns. Memory pressure also exceeded
1% during the first turn. Use the timing overlap to identify stalls, not
to estimate an FPS improvement. The test did not clear the driver's cache
or isolate compiler CPU time from other waits inside the Vulkan call.

### Background build

```text
Original pipeline ready
  |
  +-- short variant ready for this mask -> use it
  |
  +-- otherwise -> draw with the original pipeline
                   queue the short build once on a worker
                   publish it only after successful creation
```

The worker uses a copy of the draw state and targets. Replay checks the
current descriptor set on each draw. The original pipeline stays active
if a required table is no longer empty or the build failed. Measure the
first camera sweep separately from a repeat. A stationary average can
hide a delay during the first sweep.

## Controlled transitions in Market

The temporary test renderer used a real storage buffer already allocated
by the renderer. It changed only a fully null read-only vertex table.
In alternate eight-frame blocks it bound one byte of the zero buffer at
offset zero to one slot, rotating through all 16 slots. A non-null handle
requires the original pipeline. The lookup functions in
`DefineGlobalMemoryFunctions` read elements of 4, 8 or 16 bytes. One byte
holds no complete element, so the load has the same empty range. This
exercises selection without introducing readable game data.

The test compared the bound graphics pipeline with the short pipeline for
each eligible pipeline entry after binding. It recorded transitions between
successive observations of the same entry. The final complete counter
report covered 11,000 selections.

| Check | Count |
|---|---:|
| Non-null slot, original pipeline | 5,431 |
| Empty table, short pipeline | 5,569 |
| Short to original | 674 |
| Original to short | 659 |
| Wrong pipeline | 0 |
| Reused descriptor set in the checked draws | 0 |

All slots appeared in the occupancy log. Both camera samples had zero
missing draws. This test does not cover a game table with readable data
or a switch involving a reused descriptor set. The test changes stayed
in a separate build outside the source tree.

## Four-area route

We tested the same renderer as the installed short build. We enabled
`RX_VK_LOG_VERTEX_TABLES=1` in both modes. The first launch enabled
`RX_VK_TURNIP_VERTEX_SHORT`. The control disabled it. We used the
[range test memory controls](market.md#stationary-market-range-test),
synchronous pipelines and `RX_VK_PRECOMPILE=0`. We teleported as a child
from the same save in each launch. Each sample started after at least
18 seconds and a check for five seconds without missing draws, pipeline
waits or translation. We checked the scene and game picture each second.

| Area in order | FPS off | FPS on | P99 ms off | P99 ms on | Table builds off / on |
|---|---:|---:|---:|---:|---:|
| Kokiri Forest | 25.91 | 25.63 | 49.22 | 50.58 | 0 / 0 |
| Hyrule Field | 26.94 | 26.87 | 56.65 | 60.56 | 0 / 0 |
| Kakariko Village | 18.51 | 18.87 | 101.48 | 95.37 | 1,230 / 1,264 |
| Zora's Domain | 19.58 | 19.28 | 75.20 | 86.02 | 0 / 0 |
| Kakariko directly from save, separate launches | 19.41 | 19.49 | 72.36 | 83.28 | 1,299 / 1,291 |

Each row used one 32-second sample per mode. P99 is the 99th percentile
of frame time. Both modes sampled 1050 MHz throughout. All ten samples
passed the pressure checks and had zero missing draws, pipeline waits
and translations. The queue reported pressure outside the samples. The
guard stopped an extra return to Kokiri after all four enabled samples.
The control stopped after Zora's Domain. These are spot checks. The
small FPS differences do not establish a general gain or regression.

Across the four launches, including travel and startup, the diagnostic
logged 16,153 table builds. All had mask zero. The table counts in the
chart include only complete reporting periods inside each sample. Zero
builds does not rule out a reused set. No natural transition to a populated
table was observed. The enabled route reported 32 short pipeline builds,
the direct village run 20, and neither reported a short pipeline failure.

We compared two 1280 × 720 bridge images per area and mode after timing.
The mean absolute difference per channel on a 0–255 scale between modes
was 4.73 in the forest, 4.25 in the field, 13.92 in the village and
6.22 in Zora's Domain. On a direct repeat from the save in reverse test
order, the village difference fell to 4.15. The difference between the
two control visits to the village was 51.39. Lighting and animation
were not locked. Graphics settings were unchanged. These comparisons
cannot prove identical pixels.

## Repeat camera turns with the lower-memory startup

Two earlier control attempts stopped during the first turn. One failed
the scene check and the other reached the memory cutoff. We excluded them.
We repeated the two camera turns with the same startup controls as the
four-area test. We waited 25 seconds after arrival. There was no forced
descriptor change. Earlier visits had already used these camera angles.
We left the caches in place.

| Mode | Turn | FPS | P99 ms | Maximum ms | Frames over 100 ms |
|---|---:|---:|---:|---:|---:|
| Original | 1 | 21.50 | 83.53 | 98.70 | 0 |
| Short | 1 | 22.32 | 79.86 | 104.16 | 1 |
| Original | 2 | 22.41 | 79.94 | 85.34 | 0 |
| Short | 2 | 22.96 | 76.98 | 90.69 | 0 |

All four samples had zero missing draws and pipeline waits. The enabled
second turn reached 20.16% CPU pressure, just above the 20% limit. Treat
that turn as diagnostic only. The first enabled turn built three short
pipelines in 10.54 ms total. The longest took 5.38 ms. No short build
overlapped the 104 ms frame. The second enabled turn built none. The large
first-use stalls did not recur. Both startup policy and cache history
differed from the first test, so this does not isolate a cache effect.

The private renderer was restored. The installed player renderer still
matches the short build and `RX_VK_TURNIP_VERTEX_SHORT=1` remains set.

## Background worker camera test on 22 December 2026

We repeated the two 35-second camera samples with the background build
and the same lower-memory startup. The test used the private runtime
and warm test cache. The GPU clock samples were 1050 MHz.

| Turn | FPS | P99 ms | Maximum ms | Frames over 100 ms | Peak CPU pressure |
|---|---:|---:|---:|---:|---:|
| First | 22.65 | 80.7 | 102.4 | 1 | 20.10% |
| Repeat | 23.08 | 76.0 | 91.6 | 0 | 20.25% |

The renderer built 27 short pipelines during the launch and reported no
failed builds. Both samples had zero missing draws, pipeline waits and
shader translations. CPU pressure exceeded 20% in both samples. Treat
the results as diagnostic only. This warm test cannot show how long the
first camera turn takes with a cold driver cache.
