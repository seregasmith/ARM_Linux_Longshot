# Market GPU pipeline creation on Odin 3

The [earlier uniform reuse test](market.md#shared-vertex-shader-in-ranks-2-3-and-6)
measured a real loss of about 9% in FPS. Changing the shader also changed
when Longshot created the graphics pipelines. The original programs
passed the early cache check. Longshot created the rewritten programs'
pipelines later, at first use. Switching the creation order reversed the
result.

The [seven-pipeline test](#follow-up-with-the-same-seven-pipelines) below
links the loss to the size of the private memory buffer.

## Executable comparison

On 22 December 2026 the Odin 3 reported Adreno 830, Turnip Mesa
27.0.0-devel, `VK_KHR_pipeline_executable_properties` revision 1 and
`pipelineExecutableInfo = true`. The test used private Longshot builds
and the existing driver. The installed renderer stayed in place.

We used the three program keys from ranks 2, 3 and 6 of the earlier
Market profile. The keys, caches, intermediate representations and
assembly stayed on the handheld. These ranks identify programs in that
profile only.

1. Enable the extension and feature at device creation. Request
   `VK_PIPELINE_CREATE_CAPTURE_STATISTICS_BIT_KHR` for the selected
   pipelines. Enumerate the executables and query their statistics.
2. Get the internal representations from a second build of the same
   pipeline with the internal representation flag and no application
   cache. Compare the statistics with the first build. All matched.
3. In the controlled tests, request both flags on the actual pipelines.
   Track which handles Longshot bound. Compare assembly instructions
   after excluding comments. Compare all statistics, including the
   subgroup size, for each program and stage.

| Main vertex executable | Original | Reuse 74 | Reuse 31 |
|---|---:|---:|---:|
| Registers | 48 | 48 | 48 |
| Subgroup size | 64 | 64 | 64 |
| Maximum waves per core | 4 | 4 | 4 |
| Instruction count including NOPs | 17,346 | 17,346 | 17,346 |
| NOPs | 8,280 | 8,280 | 8,280 |
| Private store components (STP) | 197 | 197 | 197 |
| Private load components (LDP) | 202 | 202 | 202 |
| Preamble instructions | 1,364 | 1,364 | 1,364 |

These are compiler statistics. They cannot measure the number of active
waves or memory transactions during play. The main vertex shader uses
private memory even in the control. There is no increase in the private
load or store counts. The binning vertex shader and each corresponding
fragment shader also matched. There were no instruction differences in
the IR3 assembly for any of the nine program and stage combinations.

## Creation order test

Keep 1536 × 864 input and output, fixed camera, handheld settings,
Snapdragon GSR 2, the short vertex variant and all draws. Leave the
sparse and page experiments off. Keep the 1050 MHz GPU clock. Use
`RX_VK_PASS_TIMING=2` only for the program comparison. The timestamps
slow down the game.

In the normal path the early check asks for existing pipelines with
`VK_PIPELINE_CREATE_FAIL_ON_PIPELINE_COMPILE_REQUIRED_BIT`. For the
controlled early path, allow creation at this check. For the late path,
return compile-required at this check and build on demand. Both
controlled paths use the same capture flags and a null application
cache for the selected programs. The early path made 16 pipelines and
the late path made seven. In each controlled test Longshot bound seven.
The header control increases the SPIR-V ID bound by one. It changes no
shader instruction.

| Program version | Creation | GPU ms/frame for the three programs | Draws/frame for these programs |
|---|---|---:|---:|
| Original | Normal, early hit | 5.361 | 64.9 |
| Reuse 74 | Normal, late build | 9.575 | 64.8 |
| Reuse 31 | Normal, late build | 9.425 | 64.0 |
| Reuse 74 | Forced early | 5.350 | 64.9 |
| Original | Forced late | 9.434 | 63.8 |
| Header only | Forced early | 5.402 | 65.0 |
| Header only | Forced late | 9.354 | 63.8 |

The table uses the last complete 600-frame report per launch. In the
header control, the three programs cost 3.95 ms more per frame when
created late. Total GPU time increased by 4.03 ms in six pairs of
120-frame intervals matched by draw count. There were no pipeline waits
or shader translations in the samples. The cost persisted after warm-up.

## Full speed check

Turn off per-program timing. Keep executable capture on for the selected
programs. Warm up for at least 45 seconds. Measure 63 seconds in each
launch. The table shows launch order. FPS uses the full sample. GPU time
uses complete 120-frame reports in the sample.

| Vertex shader | Pipeline creation | FPS | GPU ms/frame | P99 frame time (ms) |
|---|---|---:|---:|---:|
| Original | Early | 17.660 | 48.188 | 76.80 |
| Reuse 74 | Late | 16.073 | 52.143 | 82.71 |
| Original | Late | 16.220 | 52.050 | 81.98 |
| Reuse 74 | Early | 17.780 | 47.844 | 75.28 |

Match early and late intervals by draws per frame within 0.5%. Use each
interval once. The late path was slower in all 15 pairs. Mean draws per
frame were 2539.7 early and 2538.3 late.

```text
GPU time per frame, matched intervals (one block is about 2 ms)
Early  ████████████████████████    47.987 ms   17.707 FPS
Late   ██████████████████████████  52.093 ms   16.138 FPS
```

The late path added 4.106 ms of GPU time and reduced FPS by 8.9%.
Within each shader version, all eight original pairs and all seven
reuse pairs were slower on the late path. With creation held fixed,
the rewrite gained 0.111 FPS early and lost 0.176 FPS late in separate
matched comparisons. One launch per condition cannot establish a small
gain. Intervals in a launch share one process.

The queue flagged CPU and disk stalls across the jobs. Within the four
measurement windows, maximum CPU, memory and disk pressure were 17.96%,
0.72% and 0.36%. All were below the respective 20%, 1% and 10% limits.
The GPU stayed at 1050 MHz. There were no pipeline waits or shader
translations in those windows. We excluded one interrupted Market run
from the earlier program timing tests and repeated it.

## What changes with creation

The early cache check in `gpu/vk/vk_draw.cpp` changes the set and order
of pipeline builds. The experiment isolates this path. It does not
separate the time of creation from the number of pipelines created or
their allocation order. The extra GPU time continued after compilation.
The original 9.2% loss can occur with unchanged shader instructions.

One possible cause is private memory. In mesa-gen8 at `9c7e022`,
`tu_setup_pvtmem` in `src/freedreno/vulkan/tu_shader.cc` grows a shared
buffer for each private memory layout. It rounds the capacity up to a
power of two. Each shader keeps a reference to the buffer and the sizes
in use when Turnip sets up the shader. An earlier shader can therefore
have different memory settings from a later shader with the same code.

We used `TU_DEBUG=bos` in two additional launches per path with the
header control. The last reported private memory total before each
early capture was 12 MiB in the first launch. In the repeat, 14 captures
followed a 12 MiB report and two followed a 36 MiB report. In each late
launch all seven captures followed an 84 MiB report. These are totals
for the device. They do not identify the buffer or stride used by a
specific shader. The extra logging runs failed scene or log validation.
Use these observations only to plan a test. They supply no performance
data or proof of the cause.

## Follow-up with the same seven pipelines

On 22 December 2026 we repeated the test with the original shaders.
We kept mesa-gen8 and the installed Longshot renderer unchanged. The
private renderer ran on the Odin 3 from secondary storage.

1. Defer creation until first use. Record the pipeline keys for the
   three programs on the device. Confirm that Longshot created and
   bound seven distinct pipelines.
2. Allow early creation only for those seven keys. Verify the key set
   and the bound handles in each process. All accepted runs created
   and bound exactly those seven for the selected programs.
3. Read the size of the private memory buffer that each vertex shader
   retained. This required a read-only diagnostic in the test renderer
   for the installed AArch64 Turnip binary. We checked its file hash
   before each batch and used the object layouts from the driver
   symbols, compiled functions and Mesa source. This field is outside
   the Vulkan executable API. Do not reuse the layout on another build.
4. Repeat with statistics and internal representation capture off.
   Keep the same null application pipeline cache for these builds.
   For runs with capture on, compare all seven keys, each with a main
   vertex, binning vertex and fragment stage. All 21 sets of statistics
   and assembly instructions matched between the original early and
   late paths and both forced growth tests.

The table uses matched 120-frame intervals at 1536 × 864 and 1050 MHz,
with program timing off. Match by draw count within 0.5%, without reuse.

| Executable capture | Creation | Buffer size | Pairs | FPS | GPU ms/frame |
|---|---|---:|---:|---:|---:|
| On | Early | 12 MiB | 7 | 17.765 | 48.143 |
| On | Late | 24 MiB | 7 | 16.170 | 52.071 |
| Off | Early | 12 MiB | 7 | 17.772 | 47.900 |
| Off | Late | 24 MiB | 7 | 16.165 | 52.086 |

Pooling the two launches per path and matching again gave 17.766 versus
16.168 FPS. Late creation cost 4.065 ms more GPU time per frame and
reduced FPS by 9.0%. All 14 pairs were slower. The intervals share
four launches. They are not 14 independent repeats.

The size is for a shared buffer. Do not multiply by seven. The Adreno
830 definition in Mesa uses six shader processor cores and 4096 fibers
per core. Turnip sets the vertex private memory size per item from
the current allocation. This implies 512 bytes per fiber for 12 MiB,
1024 for 24 MiB and 2048 for 48 MiB. These are allocation sizes.
The shader's private load and store instructions stayed the same.

### Force growth before early creation

Create a separate vertex pipeline with a dynamically indexed local
array just before the first selected pipeline. Destroy the extra
pipeline immediately. Never submit it for drawing. Use the same
procedure with a small array that needs no private buffer. Turnip
keeps the larger device buffer after it destroys the extra pipeline.

| Early creation, capture off | Size for all seven | Matched FPS | GPU ms/frame |
|---|---:|---:|---:|
| Small array | 12 MiB | 17.654 | 48.114 |
| Medium array | 24 MiB | 14.983 | 56.129 |

The medium array slowed all seven matched intervals. With capture on,
the full 63-second samples gave 17.74 FPS without the extra pipeline,
15.00 FPS at 24 MiB and 12.73 FPS at 48 MiB. These last three figures
use whole launches. Growth can change subsequent allocations for other
programs too. The full-frame loss in the forced test overstates the
effect on the selected programs alone.

### Cost of the selected programs

Use the last complete 600-frame report per launch with program timing
on. This timing adds overhead. Use it to compare the cost of the same
programs separately from the FPS tests.

| Creation and buffer | Program 2 ms | Program 3 ms | Program 6 ms | Total ms/frame | Draws/frame |
|---|---:|---:|---:|---:|---:|
| Early, small control, 12 MiB | 2.062 | 1.967 | 1.237 | 5.266 | 64.0 |
| Early, forced to 24 MiB | 3.612 | 3.779 | 2.133 | 9.524 | 63.8 |
| Late, natural 24 MiB | 3.581 | 3.664 | 2.154 | 9.399 | 64.8 |

```text
GPU time for the three programs (one block is about 0.5 ms)
Early 12 MiB   ███████████          5.27 ms
Early 24 MiB   ███████████████████  9.52 ms
Late  24 MiB   ███████████████████  9.40 ms
```

With creation held early, growing the buffer added 4.258 ms to these
programs. Natural late creation added 4.133 ms. The two 24 MiB results
differ by 0.125 ms. This is strong evidence that the larger private
memory allocation accounts for the original regression. We did not
measure cache misses or isolate the address from the stride. The test
cannot identify the hardware mechanism or rule out smaller effects.

The queue flagged pressure over several whole jobs. All 11 accepted
63-second measurement windows passed the pressure checks. CPU, memory
and disk pressure peaked at 18.46%, 0.02% and 0.92% respectively.
No measured frame waited for a pipeline, translated a shader or omitted
a draw. One additional launch never reached Market and was excluded.
There was one launch per program timing condition.

### Recommendation

Keep uniform reuse off. Test whether Longshot can prepare the seven
pipelines before private memory grows on a cold start, with no executable
capture or driver object inspection. Measure startup cost and check the
buffer size in a separate diagnostic run. Recovering the fast path only
restores the prior baseline. Test the castle and village views separately
before applying this result to long views.
