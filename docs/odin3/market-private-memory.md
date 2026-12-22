# Oversized private memory allocations in Market on Odin 3

We found **37 distinct compiled shaders across 50 pipelines and 46
Longshot programs** in the stationary Market test. Two vertex shaders
accounted for most of the measured improvement when we changed the
order of pipeline creation. The [previous seven-pipeline test](pipeline-executables.md)
explains why this order matters.

## Scope and method

We used the Odin 3 on 22 December 2026 with Adreno 830, Turnip Mesa
27.0.0-devel, 1536 × 864 input and output, 1050 MHz GPU, Snapdragon GSR 2,
dynamic resolution off and the short vertex variant on. We left uniform
reuse, sparse reads and the page-table experiment off. Normal loading
had no special treatment for the seven pipelines from the previous test.

A private Longshot build recorded binds at the renderer's graphics and
compute call sites, including internal passes. At each bind it identified
the pipeline. Once per reporting interval it inspected the driver shader
objects for the six graphics and compute stage slots. The test read
Turnip data on the host. It did not change the driver. This diagnostic
depends on the exact driver binary. We checked its hash before launch.
The Vulkan executable extension alone does not report the allocation.

For each stage we took the maximum private memory requirement of the
main, binning, safe constant and associated binning variants. We used
the actual size of the buffer retained by the shader. We grouped equal
compiled code across pipeline states using a 64-bit fingerprint of the
variant binaries. A shader can have the correct size in one pipeline
and an oversized allocation in another. The totals below cover only
affected instances.

We used the allocation rule in `tu_setup_pvtmem` in
`src/freedreno/vulkan/tu_shader.cc` at mesa-gen8 `9c7e022`. Round a
nonzero requirement up to a multiple of 512 bytes, then to a power of
two. Multiply by 4096 fibers per core and six cores. A 1536-byte
requirement therefore needs 48 MiB under this rule. Count only sizes
above that minimum. The vertex and compute shaders used separate
per-fiber and per-wave layouts. The device shared the three buffers
across shaders. Adding their sizes once per pipeline would overstate
memory use.

## Census at normal startup

| Group | Codes | Pipelines | Minimum → assigned | GPU ms/frame |
|---|---:|---:|---|---:|
| Vertex built during loading | 15 | 23 | 12 → 24 MiB | 4.264 |
| Short vertex built during play | 14 | 19 | 12 → 24 MiB | 3.142 |
| Mesh fallback compute | 7 | 7 | 12 or 24 → 48 MiB | 1.657 |
| Other compute dispatch | 1 | 1 | 12 → 48 MiB | 0.221 |
| **Total** | **37** | **50** | | **9.284** |

The 29 vertex shaders requested 512 bytes each. Four compute shaders
requested 512 bytes and four requested 1024 bytes. No fragment shader
or other graphics stage had an oversized buffer. In the larger sample,
eight of the affected binaries also had a correctly sized instance.

Two detailed launches covered 900 and 905 bound pipelines. We took the
union of the affected sets. One low-frequency shader appeared in only
one of these launches. Two earlier surveys found the same 37 binaries.
We checked the partial intervals at the edges of the measurement
windows. They added no new affected binaries.

For GPU costs, average each launch's complete 120-frame reports, then
average the two launch means. Seven reports qualified in the first
launch and six in the second. Count a missing shader as zero. Each
affected pipeline had a timing entry. The graphics times cover all
work in runs of draws with that pipeline, including fragment work.
Compute timings cover dispatch spans and can include synchronization.
We separated task and mesh dispatches from preparation. Timestamps add
overhead. **The 9.284 ms is time exposed to the problem. It is not a
prediction of time saved.**

## Measured improvement from Longshot alone

The normal load created 61 graphics pipelines from 22 programs whose
vertex shader needed 1024 bytes. Only one of those 61 pipelines appeared
in the timed Market sample. Delaying that one program alone did not
help. The other programs still grew the shared vertex buffer.

In a private test, make the early cache check report a miss for all 22
programs. Let the usual first-use path create their pipelines. This
uses a list specific to this scene and build. It requires no Mesa edits.
All 1081 observed startup pipeline builds with a 512-byte vertex
requirement then retained 12 MiB. Previously 404 of them retained
24 MiB. These counts include pipelines never used in Market.

After the change, **22 binaries across 27 active pipelines** still had
oversized allocations in both detailed launches. All were short vertex
or compute shaders. The 22 matched loading-time vertex pipelines
with identical program and compiled shader groups took 4.26 ms before
and 2.83 ms after on average. Draw counts varied, especially at rank 7.
Ranks 1 and 2 had the same three draws per frame in both modes. Together
they fell from 3.03 to 1.75 ms, a saving of about 1.27 ms per frame.

### FPS with profiling off

Warm up at least 45 seconds. Measure 63 seconds per launch through
the queue. Match complete 120-frame intervals within 0.5% by draw count
without reuse. The launch order was deferred, normal, deferred, normal.

| Creation policy | Draws/frame | GPU ms/frame | P99 frame time (ms) | FPS |
|---|---:|---:|---:|---:|
| Normal | 2547.6 | 48.006 | 76.468 | 17.720 |
| Defer the 22 programs | 2544.6 | 46.819 | 73.438 | 18.210 |

All 16 matched intervals were faster with deferral. The two comparisons
gave gains of 0.55 and 0.43 FPS. The pooled result is **+0.49 FPS
(+2.8%)**. The pairs share four processes. They are not independent
launches. The queue reported pressure over the full jobs. All eight
measurement windows for the final detailed and FPS comparisons passed
the pressure checks. CPU, memory and disk stalls peaked at 18.68%,
0.54% and 0.45%. There were no measured pipeline waits, shader
translations or omitted draws. These tests do not establish the cost
of compiling at first use during loading or scene changes.

## Potential beyond the measured gain

```text
Stationary Market at full resolution           FPS
Normal creation                        17.72  measured
Defer 22 programs                      18.21  measured
Also reduce short vertex allocations   18.39–18.57  scenario
```

The matched vertex work fell by about 34%. For planning, apply half
or all of that relative reduction to the 3.14 ms of affected short
vertex draws. This saves an additional 0.53 to 1.06 ms if the saving
transfers directly to frame time. Divide 1000 by the new frame time
in milliseconds, starting from 1000 / 18.21. This gives a total
improvement of **0.67 to 0.85 FPS** over normal creation. It is a
sensitivity test. The additional gain could be zero. Shader work,
overdraw and timestamp overhead differ between groups.

The 1.88 ms of affected compute work uses a separate memory layout.
We have no measured reduction factor for it. We credit no compute
gain in the estimate. The next test should prepare the short variants
at ranks 3, 6 and 8 before the vertex buffer grows. Check their actual
allocation, first-use stalls and FPS. Repeat with a different camera
direction before applying the estimate to a view of the castle or
the village gate.

## Complete list by measured cost

Ranks are specific to this census. Keep the exact mapping on the Odin
in the benchmark directory under `market-private-memory/`.
`rank.csv` gives the summary, `affected.csv` maps each rank to the local
programs and pipelines per launch, and `triggers.csv` identifies the
programs that can grow the vertex buffer. Pipeline handles apply only
to their source process. Use the program and code identifiers for
comparisons across launches.

| Rank | Shader use | Affected pipelines | MiB needed → assigned | GPU ms/frame |
|---:|---|---:|---|---:|
| 1 | Vertex at load | 2 | 12 → 24 | 1.546 |
| 2 | Vertex at load | 1 | 12 → 24 | 1.482 |
| 3 | Short vertex | 1 | 12 → 24 | 1.179 |
| 4 | Mesh fallback | 1 | 24 → 48 | 0.665 |
| 5 | Mesh fallback | 1 | 12 → 48 | 0.604 |
| 6 | Short vertex | 1 | 12 → 24 | 0.590 |
| 7 | Vertex at load | 2 | 12 → 24 | 0.446 |
| 8 | Short vertex | 1 | 12 → 24 | 0.432 |
| 9 | Vertex at load | 3 | 12 → 24 | 0.346 |
| 10 | Short vertex | 2 | 12 → 24 | 0.307 |
| 11 | Mesh fallback | 1 | 24 → 48 | 0.271 |
| 12 | Compute dispatch | 1 | 12 → 48 | 0.221 |
| 13 | Short vertex | 1 | 12 → 24 | 0.165 |
| 14 | Vertex at load | 2 | 12 → 24 | 0.155 |
| 15 | Short vertex | 3 | 12 → 24 | 0.147 |
| 16 | Short vertex | 2 | 12 → 24 | 0.098 |
| 17 | Short vertex | 1 | 12 → 24 | 0.084 |
| 18 | Vertex at load | 2 | 12 → 24 | 0.082 |
| 19 | Short vertex | 1 | 12 → 24 | 0.082 |
| 20 | Vertex at load | 1 | 12 → 24 | 0.081 |
| 21 | Vertex at load | 1 | 12 → 24 | 0.073 |
| 22 | Mesh fallback | 1 | 24 → 48 | 0.060 |
| 23 | Mesh fallback | 1 | 24 → 48 | 0.053 |
| 24 | Short vertex | 2 | 12 → 24 | 0.037 |
| 25 | Vertex at load | 1 | 12 → 24 | 0.033 |
| 26 | Short vertex | 1 | 12 → 24 | 0.015 |
| 27 | Vertex at load | 2 | 12 → 24 | 0.008 |
| 28 | Short vertex | 1 | 12 → 24 | 0.005 |
| 29 | Vertex at load | 1 | 12 → 24 | 0.004 |
| 30 | Vertex at load | 1 | 12 → 24 | 0.003 |
| 31 | Vertex at load | 1 | 12 → 24 | 0.002 |
| 32 | Vertex at load | 2 | 12 → 24 | 0.002 |
| 33 | Mesh fallback | 1 | 12 → 48 | 0.002 |
| 34 | Mesh fallback | 1 | 12 → 48 | 0.002 |
| 35 | Short vertex | 1 | 12 → 24 | 0.001 |
| 36 | Short vertex | 1 | 12 → 24 | 0.001 |
| 37 | Vertex at load | 1 | 12 → 24 | <0.001 |
