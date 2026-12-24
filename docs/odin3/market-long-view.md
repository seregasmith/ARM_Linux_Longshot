# Castle Market long view on Odin 3

## Empty launch file, 24 December

The first empty-file launcher left the cutoff off. The test also forced
ordinary Auto. The performance test below applied both reductions.

| Child Market entrance | Draws/frame | GPU ms | FPS |
|---|---:|---:|---:|
| Auto, cutoff off | 2735 | 53.18 | 16.96 |
| Auto (Market 60%), cutoff off | 2695 | 48.04 | 18.22 |
| Auto (Market 60%), cutoff 64 | 2487 | 46.18 | 18.97 |

GPU time fell 9.7% with foliage alone and 13.2% with both changes.
Each private launch had five complete 120-frame
intervals at 1050 MHz, 1536 × 864 and GSR 2. Camera yaw matched.
The two controls were 5 and 7 cm from the cutoff test position. The installed game separately measured
39.82 ms in Market and 43.14 ms in Kakariko. Two Village views with
moving scenery could not rule out flicker.

## Distant characters in Market

The 64-sample test reports 1–63 visible depth samples as zero. The game
can then omit visible parts until they cover more samples. At night the
two entrance views differed by 2 cm with the same camera yaw. Neither
run skipped depth draws with the hidden-character filter. Moving actors
prevented a pixel match for individual characters.

Keep actual counts and **Auto (Market 60%)**. The launcher can make
this change without a game rebuild. Check the same NPC during approach.

## Kakariko Village artefacts

Both controls changed visible detail. At the entrance, 60% tree and bush
distance alone changed 547 pixels in both repeats. The 64-sample cutoff
alone changed 77. Farther into the Village the counts were 35 and 356.
Use the [pixel test](geometry-visibility.md#early-rejection-with-shorter-tree-and-bush-distance)
at 1280 × 720. These fixed views cannot identify individual objects
or confirm the cause of flicker.

At the Village entrance, restoring Auto and actual counts cost 3.69 ms
of GPU time (38.90 → 42.59 ms, 22.02 → 20.13 FPS) across two launches.

The optional `RX_VK_OCC_MIN_SAMPLES=64` test affects only child Market.
Select **Auto (Market 60%)** for Tree and bush distance. For one run,
use `system/detail:foliage_distance=6` in `LONGSHOT_SET` instead of the
menu choice. Replace any existing override for this key.
Only child Market gets both changes. Other maps use Auto and actual
counts. A manual 60% still applies everywhere. To disable both tests
on the old or new build, use distance 5 (Auto) and cutoff 0.

On Odin 3 at 1536 × 864 and GSR 2, one Market run with VRS off gave
48.35 ms on Auto, 44.08 ms with distance alone, 44.10 ms with rejection
alone and 40.53 ms with both (−16.2%, 17.58 → 20.92 FPS). Peak RSS was
5626 → 5628 MiB. Peak GPU allocation was 5263 → 5231 MiB.
The test script applied the settings. Travel tests stopped when free
memory was low.

## Camera

Keep Object detail distance on Auto. The [camera test](camera-distance.md#castle-market-on-430)
found 750,000 more vertex calls per frame facing the street. Fragment
calls fell. The counters cannot identify individual buildings.

## Results on 4.3.0

Turnip at 1,050 MHz, 1536 × 864 input and output, GSR 2. Disable dynamic
resolution, frame generation and VSync. Use the [five vertex programs](vegetation-mesh.md#two-normal-vertex-programs)
and a fixed entrance camera. After 45 seconds, use clean 120-frame
intervals. Each row gives the highest sampled memory in its timing
windows. RSS and GPU allocation overlap.

| Test and tree distance | GPU ms | FPS | Peak RSS / GPU allocation, MiB |
|---|---:|---:|---:|
| A, Auto | 48.21 | 17.49 | 5867 / 5438 |
| A, 75% | 44.38 | 19.00 | 5797 / 5247 |
| B, Auto, VRS off | 48.68 | 17.36 | 5694 / 5261 |
| B, Auto, 2×2 | 46.81 | 18.25 | 5933 / 5336 |
| B, 75%, 2×2 | 43.68 | 19.63 | 5841 / 5292 |
| B, 60%, 2×2 | 42.87 | 19.97 | 5898 / 5261 |

Use `RX_VK_ASYNC=1` and a 32 MiB target pool for both tests.
Auto left the render thread off because the GPU had no buffer-pool
mirrors. This gave 15.49 FPS at 48.00 ms in a separate A control.
The player screenshot already shows the render thread active.

- **A** used VRS off, 96 MiB of spare capture buffers and a 2048 MiB
  texture budget. Compare 75% with the mean of both controls in the
  same launch. FPS rose 8.7%. GPU time fell 7.9%.
- **B** used 64 MiB of spares, a 1536 MiB texture budget and
  `MALLOC_MMAP_THRESHOLD_=131072`. Compare one control with two
  `RX_VK_VRS=2x2_all` launches in opposite distance orders. At 60%,
  FPS rose 15.0%. GPU time fell 11.9%. Peak RSS rose 204 MiB.
  Launch variation prevents assigning that increase to VRS alone.

Shorter distances can remove distant trees and shadows. VRS can soften
detail. These older tests used no [visibility threshold](geometry-visibility.md#castle-market-on-430).
We did not check image quality in motion. Six launches stopped
during warm-up. Available RAM fell below 850 MiB in four monitored failures.

Keep the existing shader. At Auto with 2×2 shading, a page lookup change
and a second instruction schedule took 47.05 and 47.43 ms. Leave
`TU_DEBUG` unset. Forced GMEM took 80 ms. The other driver tests came
within 0.5 ms of the controls.
