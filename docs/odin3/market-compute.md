# Market compute pipelines on Odin 3

Keep the [three short vertex pipelines](market-short-preparation.md) prepared.
Leave `RX_VK_TURNIP_COMPUTE_WARM` unset. Early creation of both mesh
fallback pipelines gave no FPS gain on 22 December 2026.

## Test

Use the stationary Market view at 1536 × 864 with dynamic resolution
off, GSR 2 and the GPU at 1050 MHz. Use the existing cache, the same
22 deferred programs and the same three short vertex hints in all runs.
Allow 45 seconds for warmup. Measure 63 seconds per launch.

For the experiment, set `RX_VK_TURNIP_COMPUTE_WARM` to the two cached
program keys in order of increasing private memory demand. Use rank 5
first and rank 4 second from the [private memory census](market-private-memory.md).
Use 16 hex digits per key with a comma between them. Keep the keys on
the device. The switch changes creation order. It does not change shader
instructions.

| Launch order | FPS | GPU ms/frame |
|---|---:|---:|
| Control | 18.636 | 45.789 |
| Early | 18.438 | 46.188 |
| Early | 18.496 | 46.011 |
| Control | 18.686 | 45.767 |

Match 120-frame intervals across launches by draw count within 0.5%.
Use each interval once. Early creation was slower in 15 of 16 pairs.
These intervals come from four launches. They are correlated.

| Matched intervals | Draws/frame | GPU ms/frame | P99 frame time (ms) | FPS |
|---|---:|---:|---:|---:|
| Control | 2543.4 | 45.769 | 72.498 | 18.670 |
| Early | 2545.1 | 46.081 | 72.930 | 18.497 |

The result matches the historical 18.50 FPS within rounding.
It is 0.173 FPS below the current control. Both pipelines were ready
in 8.6 to 8.9 ms total at startup. All three short vertex pipelines
were used. There were no cold pipeline waits or translations in the
measurement windows.

The queue flagged CPU pressure across each full launch. One launch
also had memory pressure. During measurement, peak stalls were 19.71%
for CPU, 0.36% for memory and 0.72% for I/O. Treat this as a local
comparison. The small FPS difference can vary across sessions.

## Private memory and shader time

Use two separate diagnostic launches for GPU timestamps. Profiling adds
overhead. Exclude these launches from the FPS comparison.

| Mesh fallback | Buffer before → early | GPU ms/frame before → early |
|---|---:|---:|
| Rank 4 | 48 → 24 MiB | 0.6667 → 0.6706 |
| Rank 5 | 48 → 12 MiB | 0.6046 → 0.6066 |
| Combined time | | 1.2713 → 1.2771 |

Both compiled shader fingerprints matched the control. The number of
pipelines with oversized buffers fell from 24 to 22. Turnip can share
these buffers. Do not add the two size differences to estimate a
reduction in total GPU memory.

The two shaders took about 0.006 ms longer in the diagnostic pair.
This small difference does not explain the 0.312 ms increase in GPU
time in the FPS runs. The cause of that increase remains open.
The smaller buffers alone gave no measurable speed benefit here.
