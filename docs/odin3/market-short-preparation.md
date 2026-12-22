# Prepare three short vertex pipelines in Market

On 22 December 2026 the Odin 3 reached **18.50 FPS** in stationary
Market at 1536 × 864. The [previous baseline](market-private-memory.md)
was 18.21 FPS. The same baseline repeated at 18.20 FPS in this test.

## Change

The three selected shaders are ranks 3, 6 and 8 in the
[private memory census](market-private-memory.md#complete-list-by-measured-cost).
These ranks differ from the program numbers in the earlier uniform
load experiment. All three are short vertex variants. With the
22-program deferral active, the regular versions retained a 12 MiB
private memory buffer. The background worker built the short versions
after the shared buffer had grown to 24 MiB.

Prepare only the three selected variants after their normal graphics
pipelines pass the early cache check. Record the program, pipeline
state key and empty binding mask for each hint. A hint affects
compilation only. The first draw still uses the original pipeline.
When a draw first proves the exact recorded bindings empty, the
renderer can transfer the prepared handle to that draw's pipeline
entry. The existing check verifies the required empty tables again
on subsequent draws. A missing, failed, late or mismatched preparation
leaves the normal background build available. Partial tables do not
use this path.

### Test configuration

Both switches are off by default. Keep the keys and hints in the
benchmark directory on the device.

- Enable `RX_VK_TURNIP_VERTEX_SHORT` on Turnip Adreno 830.
- Set `RX_VK_TURNIP_SHORT_DEFER` to the comma-separated 16-digit
  program keys in `delay9.keys` for both runs. These are the 22
  programs from the earlier test.
- For a separate discovery run, use `RX_VK_LOG_VERTEX_TABLES=1`.
  Match the short hints to the three ranks on the device. Leave
  this logging off for the FPS runs.
- Leave `RX_VK_TURNIP_SHORT_WARM` unset for the control. For early
  preparation, use the contents of `short10.hints`. Each entry is
  `program:pipeline:empty-mask` with 16 hex digits per field and a
  comma between entries. Recheck hints when the shader or pipeline
  cache changes.

## Full-resolution benchmark

Use the workspace renderer with GPU profiling off. Keep the Market
camera fixed, GPU at 1050 MHz, Snapdragon GSR 2, dynamic resolution
off, input and output at 1536 × 864, sparse and page experiments off
and uniform reuse off. Warm each launch for at least 45 seconds. Take
a 63-second sample. In launch order the samples gave 18.209 FPS
(control), 18.527 and 18.477 FPS (prepared), and 18.191 FPS (control).

Pool the two launches per mode. Match 120-frame intervals by draw count
within 0.5%, without reuse.

| Mode | Draws/frame | GPU ms/frame | P99 frame time (ms) | FPS |
|---|---:|---:|---:|---:|
| Defer 22 programs | 2553.4 | 46.953 | 73.792 | 18.204 |
| Also prepare the three short variants | 2549.0 | 46.106 | 72.230 | 18.501 |

All 17 matched intervals were faster with the three variants prepared.
The gain was 0.297 FPS (1.63%) against this control and 0.291 FPS
against 18.21. Matching the two launch pairs separately gave gains of
0.316 and 0.290 FPS. The intervals share four launches.

The queue reported pressure over the full jobs. The four FPS windows
passed the pressure checks. CPU, memory and disk stalls peaked at
18.91%, 0.03% and 0.40% in these windows. There were no pipeline waits,
shader translations or omitted draws in the samples. Both prepared
runs took exactly three early handles. The controls took none.

## Allocation and GPU time check

A separate instrumented renderer checked the bound shader fingerprints,
the buffer sizes and the time of each draw. Each target had one draw
per frame. The first comparison used the hint discovery run as control.
The repeat below had hint logging off in both modes. Times include
other work in the draw. GPU timestamps slow the game.

| Census rank | Normal GPU ms/frame | Prepared GPU ms/frame | Shared buffer |
|---|---:|---:|---|
| 3 | 1.1560 | 0.6959 | 24 → 12 MiB |
| 6 | 0.5888 | 0.2252 | 24 → 12 MiB |
| 8 | 0.4283 | 0.2234 | 24 → 12 MiB |
| **Total** | **2.1731** | **1.1445** | |

```text
Three draws per frame, logging off
Normal     ██████████████████████  2.17 ms
Prepared   ███████████             1.14 ms
```

The first comparison gave 2.2765 versus 1.1610 ms. Both comparisons
kept the same compiled shader fingerprints, with a 512-byte private
memory requirement per target. The number of oversized pipelines fell
from 27 to 24. The smaller buffer is shared. These figures do not imply
a 36 MiB reduction in total memory use.

Keep this opt-in. The test relies on device-local hints and a specific
cache state. It did not measure cold startup cost, check visual parity
or vary the camera direction. The installed renderer and Mesa stayed
unchanged.
