# Odin 3 vertex read lifetime

The shared vertex shader ran faster in both long-distance views. The compiler
used the same number of registers and generated fewer private-memory loads and
stores. Keep the experiment off by default until an image comparison is available.

## What changed

The [read order test](vertex-read-order.md) changed the order of independent
reads. This test moves each read and its unpack operations to the first
instruction that needs the result, or to an earlier safety boundary.
A read that supplies another read's address must finish before that use.
The pass stops at control flow, stores, barriers and unknown calls.

```text
Control   read A → unpack A → independent work → use A
Delay     independent work → read A → unpack A → use A
```

In each of the three modules, the pass moved 72 reads and 243 unpack operations.
Only one pair of reads changed order. The sum of the distances from read to
use or boundary fell from 25,103 to 6,749 SPIR-V instructions (73.1%).
The peak stayed at 50 pending results. These distances estimate live ranges
before compilation. They do not measure physical register lifetimes.

## Turnip compiler results

All selected pipelines had the same vertex executable statistics within
each mode. Values are per executable from `VK_KHR_pipeline_executable_properties`.

| Counter | Control | Delay |
|---|---:|---:|
| Registers | 48 | 48 |
| Maximum waves per core | 4 | 4 |
| Private stores (STP) | 197 | 152 |
| Private loads (LDP) | 202 | 132 |
| STP + LDP | 399 | 284 |
| Instructions | 17,346 | 16,574 |
| NOPs | 8,280 | 8,052 |
| Estimated SY stall cycles | 23,572 | 20,409 |

The compiler emitted 28.8% fewer spill-related instructions. The counters
do not give the number of bytes transferred at run time. The estimated stall
count also fell. This test cannot separate the effects of those two changes.

## GPU time for the selected programs

Use the stationary entrance views from the [geometry tests](geometry-and-fragments.md).
The Odin 3 ran at 1,050 MHz GPU frequency with fixed 1536 × 864 input and
output, GSR 2 and dynamic resolution off. Each of eight launches had at least
45 seconds of warm-up and a 90-second measurement period. Use complete
600-frame reports. Reverse the launch order for the second pair in each scene.

| Scene and programs | Control ms/frame | Delay ms/frame | Reduction |
|---|---:|---:|---:|
| Market, three, first pair | 5.305 | 4.449 | 16.1% |
| Market, three, reverse pair | 5.370 | 4.479 | 16.6% |
| Kakariko, two, reverse pair | 4.540 | 3.710 | 18.3% |

With equal weight per launch, Market saved 0.874 ms/frame. Draws per frame
changed from 64.0 to 63.8 in the first pair and from 65.0 to 63.95 in the second.
In Kakariko, the third program fell below the top 20 in both delayed launches.
Compare only the two common programs in the retained reverse pair. All four
reports had 26.6 draws/frame for these two programs. The top 20 cutoff gives
an upper bound of 4.002 ms/frame for all three after the change, compared
with 4.850 ms/frame before it. The omitted program still has a cost.

## Controls

Set `RX_VK_TURNIP_VERTEX_LIFETIME` to `control:<programs>:<early>` or
`delay:<programs>:<early>` on Adreno 830 with Turnip. Use the same two
comma-separated lists of 16-digit hexadecimal keys from the local profile.
The first list selects the three programs. The second selects seven early
pipelines. Both modes bypass the application pipeline cache for the selected
whole pipelines. Reuse the existing game cache.

For each profiled pair, the bound pipeline set, creation sequence, early
status and private buffer sizes matched. Market created all seven early.
Kakariko created seven early and one late. Each private buffer was 12 MiB.
The driver was unchanged. Program GPU time includes the work of the entire
draw. It cannot give an isolated vertex-stage time or predict FPS directly.

## Full frames with program timing off

The checkout build used the same early pipeline list in both modes. All
four launches used three prepared short vertex pipelines. After warm-up,
use complete 120-frame blocks in a 63-second window. Exclude compilation,
pipeline waits, skipped draws and high system pressure. Match blocks once
by draw count within 0.5%. Discard the interrupted Market control and use
its replacement.

| Scene | Matched pairs | GPU ms, control → delay | FPS, control → delay |
|---|---:|---:|---:|
| Market | 8 | 46.71 → 46.01 | 19.29 → 19.59 |
| Kakariko | 10 | 43.88 → 43.19 | 20.59 → 20.75 |

Mean frame time fell in 8 of 8 Market pairs and 9 of 10 Kakariko pairs.
With all clean blocks included, Market went from 19.30 to 19.57 FPS.
All clean Kakariko blocks matched. These blocks came from one usable launch
per mode in each scene. Repeat the launches to check the small FPS changes.

## Castle Market on 4.3.0, 23 December 2026

The new `address` mode also delays address calculations until their first use.
To test it, change only `delay:` to `address:` in `RX_VK_TURNIP_VERTEX_LIFETIME`.
Keep the same two lists. The default stays off.

| Odin 3, Turnip, 1,050 MHz, GSR 2 at 1536 × 864 | Delay | Address |
|---|---:|---:|
| Registers | 48 | 48 |
| Private stores + loads (compiler counts) | 152 + 132 | 113 + 107 |
| Three programs, GPU ms/frame (separate profile) | 4.57 | 4.01 |
| Full frame, GPU ms | 49.91 | 49.60 |
| FPS | 14.98 | 14.97 |

Spill counts fell 23%. The three programs had 65.1 and 64.0 draws per frame.
With profiling off, four runs at the entrance in A–B–B–A order gave 13 pairs
of 120-frame samples matched within 0.5% by draw count. GPU time fell in all
13 pairs. FPS did not improve. Image quality is unverified.
