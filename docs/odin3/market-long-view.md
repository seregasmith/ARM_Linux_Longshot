# Castle Market long view on Odin 3

The player saw **many visual artefacts in the Village**
and a visible change in Market. The cause is unknown. First test
`RX_VK_OCC_MIN_SAMPLES=0` with tree and bush distance still at 60%.
If the artefacts remain, set that distance to Auto and repeat the same view.

**Use Tree and bush distance at 75% with VRS off to limit memory use.**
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
detail. Keep effects on and the [visibility threshold](geometry-visibility.md#castle-market-on-430)
off. We did not check image quality in motion. Six launches stopped
during warm-up. Available RAM fell below 850 MiB in four monitored failures.

Keep the existing shader. At Auto with 2×2 shading, a page lookup change
and a second instruction schedule took 47.05 and 47.43 ms. Leave
`TU_DEBUG` unset. Forced GMEM took 80 ms. The other driver tests came
within 0.5 ms of the controls.
