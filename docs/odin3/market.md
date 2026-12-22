# Market at 14 FPS on the Odin 3

The GPU spent **59.58 ms** per frame in submitted work. A frame took **71.02 ms** on average.
The GPU needs less work per frame to reach 20 or 30 FPS at the same clock and resolution.

## Player session on 21 December 2026

The installed game used Turnip Mesa 27.0.0-devel on Adreno 830, Snapdragon GSR 2
and a fixed 1536 × 864 picture. Dynamic resolution was off. The recorder ran on a separate thread
with `RX_VK_RECORDER_PARTS=0`. The log confirmed child Market.

We used the last seven complete 600-present intervals with high draw counts. We excluded the transition
and the partial interval at the end. The final 120-present report fell to 7 FPS. This analysis covers
the sustained low rate. It does not explain that last drop.

| Last present | Draws/frame | FPS | Frame ms | GPU ms | First gap ms | Later gaps ms |
|---:|---:|---:|---:|---:|---:|---:|
| 10800 | 2476 | 13.99 | 71.47 | 59.24 | 6.99 | 5.27 |
| 11400 | 2459 | 14.27 | 70.06 | 59.04 | 5.94 | 5.12 |
| 12000 | 2439 | 14.20 | 70.42 | 59.12 | 6.09 | 5.22 |
| 12600 | 2500 | 14.16 | 70.64 | 59.64 | 5.93 | 5.04 |
| 13200 | 2484 | 14.12 | 70.84 | 59.42 | 5.91 | 5.49 |
| 13800 | 2560 | 13.94 | 71.75 | 60.20 | 5.81 | 5.70 |
| 14400 | 2619 | 13.89 | 71.99 | 60.40 | 6.00 | 5.60 |

```text
Mean time per frame over 4200 presents      1 block ≈ 2 ms
GPU work          ██████████████████████████████  59.58 ms
First gap         ███                              6.10 ms
Later gaps        ███                              5.35 ms
```

The GPU time accounts for 83.9% of the frame. This agrees with the reported 82–87% load.
The first gap includes the window copy. About 2.8 ms of the later gaps came before the second
recording with a draw. The gaps are distributed through the frame. Some time in them is necessary.

| Target | Time per frame | Minimum reduction in GPU time if all gaps disappear |
|---:|---:|---:|
| 20 FPS | 50.00 ms | 9.58 ms |
| 30 FPS | 33.33 ms | 26.25 ms |

At the same GPU cost, zero gaps would give 16.8 FPS. This is a calculation only.
The [camera pan](README.md#turnip-vertex-multiply-experiment) had about 1132 draws and 31.91 ms
of GPU time in the control. This view averaged 2505 draws. The builds and views differ.
Draw count alone cannot show which pass costs the most.

## CPU and memory

The device exposes eight logical CPUs. If the reported 25% covers all eight, it equals two fully
busy CPUs on average. Individual threads can still wait for each other. The render thread spent
39–41 ms in jobs and about 31 ms idle per frame. Its jobs overlap GPU work. The game never waited
for queue space in these seven intervals.

```text
Previous GPU fence → game signal → record and submit parts → GPU finishes frame
                                         ↓                        ↓
                              CPU prepares next frame        next fence
```

The [frame wait](../dev/reference/architecture.md#the-waits) limits how far the game can run ahead.
The log reported 0.1 ms of recording slot waits near the end. That counter covers only slot reuse.
The sum of fence and timeline waits across threads also cannot measure GPU time.

Longshot reported 1138–1232 MB available in late pressure reports, below its 1536 MB reserve.
It reduced the texture budget. Linux reported page allocation failures during loading and memory pressure near the end. RAM usage in GB
measures capacity. It gives no measurement of memory bandwidth. These reports show a risk of
stalls but do not establish how much time memory pressure cost.

## Which work to reduce first

We checked two earlier stationary Market benchmarks on the same device and driver at 1536 × 864.
They used different instrumentation from the player session. GPU timestamps between passes can
delay later work. Use these shares to rank costs. Do not add these times to the player session.

| GPU work | Pass timing, last full report | Share | With program timing, last full report | Share |
|---|---:|---:|---:|---:|
| Graphics passes | 46.56 ms | 74.4% | 52.53 ms | 76.8% |
| Compute dispatches | 8.47 ms | 13.5% | 8.33 ms | 12.2% |
| Mesh fallback | 3.35 ms | 5.4% | 3.35 ms | 4.9% |
| Snapdragon GSR 2 | 1.12 ms | 1.8% | 1.17 ms | 1.7% |

In the last full report of the pass timing run, the five most expensive entries all used
a 1536 × 864 colour attachment and depth. Together they took 21.68 ms per frame.
The last two full reports both put graphics at 74.4%. In the separate program timing run,
the last three put graphics at 76.8–77.0%. The [November tests](../../doc/odin3_perf.md#where-the-gpu-spends-time)
also identified graphics passes as the largest cost.

In the first 63 seconds of the measured part of the pass timing run, 848 frames averaged 74.30 ms.
The main thread averaged 9.28 ms on CPU and 64.35 ms blocked. The trace showed no pacing delay,
pipeline waits, shader translation or omitted draws. All clock samples were 1050 MHz.
These CPU and clock readings apply only to that benchmark.

Focus the next test on the cost of the draws in the main colour and depth passes.
The data cannot separate vertex work, fragment work and memory traffic within a draw.
Keep the same camera, check draw counts and compare GPU time with pass timing off.

## Repeat the analysis

1. On the device, run `python -I scripts/perf.py overlap path/to/longshot_log.txt`.
   See [the column definitions](../dev/reference/profiling.md#reading-the-renderers-log-lines).
2. Check the driver, scene, fixed picture and recorder mode in the same log. Select complete
   intervals after loading. Keep stationary and moving camera results separate.
3. For the pass breakdown, use the [timing queue](../dev/developing.md#share-a-pc-the-job-queue)
   and a private profile. Leave the camera still. Use `RX_VK_PASS_TIMING=1` for pass costs
   and `2` for a separate program timing run. Check the GPU clock and memory pressure.
   The archived runs above were the B1 samples of the Market gp and rank tests, respectively.

A new attempt with program timing on 21 December stopped during loading. The renderer reported
no completed submission for 30 seconds. The queue reported 84.6% memory stalls. We excluded this
attempt. The test runtime's previous renderer was restored. The cause of the timeout is unknown.

## What would 30 FPS require?

The player reports about 30 FPS on Switch 2. We have no matched console trace.
The same assets can require different GPU instructions. Verify the camera, internal resolution,
visible objects and effects before comparing the two systems.

The table holds the current GPU workload constant when calculating the required speed ratio.
The gap includes all time outside the GPU timestamps. These are targets, not predicted gains.

| Gap per frame | GPU budget at 30 FPS | Cut from 59.58 ms | Required GPU speed ratio |
|---:|---:|---:|---:|
| 11.44 ms, current | 21.89 ms | 37.69 ms | 2.72× |
| 5.00 ms, example | 28.33 ms | 31.25 ms | 2.10× |
| 0 ms, theoretical | 33.33 ms | 26.25 ms | 1.79× |

The player log confirms that global loads search storage buffers. On this device
[the renderer](../../gpu/vk/vk_coopmat.cpp#L833) places guest memory in device memory.
[The shader translator](../../gpu/vk/eden/shader_recompiler/backend/spirv/spirv_emit_context.cpp#L1204)
can emit a sequence of buffer range tests for an unresolved address. A vertex shader can repeat
these tests for many vertices. The player log also confirms the compute path for mesh shaders.

First measure one expensive vertex program with repeated global loads. Where the compiler can
prove the binding and range, compare a direct load with the existing search. Keep the original
search for uncertain addresses. Preserve overlapping buffer priority, missing addresses and
boundary reads. Verify the output before timing. A page table lookup alone can change the
result of a missing address. The Turnip comparison mode keeps the search and adds checks.

Compare GPU time across the whole frame with program timing off. A 5 ms saving at unchanged
gaps would give 15.15 FPS. Even a large local speedup needs a whole-frame measurement.

## Paired vertex table reads on Turnip

The [vertex shader change](../../gpu/vk/turnip_vertex_pair.h) applies to Turnip on Adreno 830
(`5143:44050000`) with `RX_VK_TURNIP_VERTEX_PAIR=1`. The default is off.
The change applies to the driver's copy of a SPIR-V module. It leaves the stored program intact.

The translator reads an entry of a buffer table through two consecutive 8-byte uniform loads.
For a constant, aligned entry in a 64 KiB bank, the test shader reads the same bytes in one
16-byte load from the same binding. It uses the first two words for the address and the last
two for the size and remaining data. The original size checks and descriptor search still run.
This tests the cost of reading table entries. It cannot establish the cost of the whole search.

```text
Original    load words 0,1   +   load words 2,3
                       ↓                    ↓
Paired      load words 0,1,2,3 → split into the same two pairs
```

The [test](../../gpu/vk/tests/shader/turnip_vertex_pair.cpp) checks the first, middle and last
entries, the binding, the two word pairs and cases where the shader must stay unchanged.
Both synthetic modules passed Vulkan 1.2 validation with scalar block layout.
On the handheld, the offline check found 17,300 unique vertex modules. It changed 1,004.
All 1,004 passed SPIR-V validation. This checks module structure. It cannot prove image quality
or the number of memory transactions after the driver compiles the shader.

### Stationary Market test

Use one ARM64 renderer in a private runtime. Use a fresh profile from the same save snapshot
for each start. Enter child Market and keep the camera still. Use the handheld profile,
Snapdragon GSR 2, fixed 1536 × 864, dynamic resolution off and frame generation off.
Use the timing queue. Set the following values for both modes.

```ini
RX_VK_PRECOMPILE=0
RX_VK_RECORDER=thread
RX_VK_RECORDER_PARTS=0
RX_VK_RECORDER_SLOT_BEGIN=1
RX_VK_FALLBACK_LATER_PHIS=1
RX_VK_BATCH_FALLBACK=0
RX_VK_FALLBACK_OVERLAP=0
RX_VK_FRAME_TRACE=1
RX_VK_PASS_TIMING=0
```

A uses `RX_VK_TURNIP_VERTEX_PAIR=0`. B uses `1`. Check for the `Turnip vertex pair` log line
only in B. Disable startup precompilation in both modes to reduce memory demand during loading.
Compare A and B with each other. The player session above used a different startup configuration.

The first B attempt failed to settle during loading with high memory and disk stalls.
Exclude it. A separate cache warm-up reached Market with synchronous pipeline creation
(`RX_VK_SYNC_PIPELINES=1`, `RX_VK_CAP_ARENA_MB=0`, `RX_VK_CAP_READY=0`).
Remove these three overrides for timing. Wait at least 45 seconds in Market and check the last
five seconds for pipeline waits, translation or missing draws. Measure the next 63 seconds.

### Result of the paired read test

**Keep the switch off.** The paired reads did not reduce GPU time. The FPS difference was
within the spread of the runs. This result leaves the cost of the address search open.

| Completed runs in order | Mode | Frames | FPS | P99 ms | Frames over 100 ms |
|---|---|---:|---:|---:|---:|
| A1 | Original | 1049 | 16.645 | 78.28 | 1 |
| B2 | Paired | 1040 | 16.508 | 79.71 | 0 |
| B3 | Paired | 1043 | 16.562 | 78.26 | 0 |
| A2 | Original | 1042 | 16.550 | 78.47 | 0 |

All four launches had memory pressure outside the measured intervals. There was a break
between the first control and the successful B runs. Use each run's own start time to
align the queue samples with the trace. All four 63-second samples passed the queue pressure
checks during measurement. Each GPU clock sample was 1050 MHz. There were no omitted draws,
pipeline waits or shader translations in those samples. Both B logs reported at least
100 changed modules. Neither A log reported a change.

We matched 15 pairs of full 120-present intervals within 0.5% of the smaller draw count.
Each interval occurs once. The intervals in a run share the same conditions.

| Mode | Draws/frame | Dispatches/frame | Passes/frame | FPS | GPU ms/frame | P99 ms |
|---|---:|---:|---:|---:|---:|---:|
| Original | 2548.6 | 150.7 | 163.9 | 16.583 | 52.287 | 78.06 |
| Paired | 2547.9 | 150.3 | 164.0 | 16.525 | 52.300 | 79.06 |

The change was −0.35% in FPS. Nine pairs were slower with paired reads.
The GPU still took about 52 ms against the 33.33 ms total frame budget for 30 FPS.
Reducing the number of SPIR-V load instructions alone did not solve this problem.

We compared two screenshots each from A2, B2 and B3 on the device after measurement.
The bridge supplied 1280 × 720 images. The game picture stayed at 1536 × 864.
The mean absolute difference between A and B was 2.51–3.90 per colour channel on a
0–255 scale. The scene was animated. The captures were from different frames and cannot
prove identical output. No visual setting changed. The private runtime's original renderer
was restored after the runs.

## One vertex address comparison per table entry

The [range experiment](../../gpu/vk/turnip_vertex_range.h) runs on Turnip Adreno 830
(`5143:44050000`) with `RX_VK_TURNIP_VERTEX_RANGE=1`. Its default is off.
The range experiment takes priority over paired loads. Leave `RX_VK_TURNIP_VERTEX_PAIR`
unset in both runs. Restart the game after changing the switch.

The renderer changes only the SPIR-V copy that it gives to the driver.
It recognizes an entry of a storage buffer table in a vertex shader. It keeps the original
descriptor length, declared length, handling of a zero size and order of the search.
It leaves segmented buffers and comparisons with other users alone.

```text
Original    address >= base  AND  address < end
Test        offset = address - base
            span   = end - base
            flag   = base AND (NOT end) AND 0x8000000000000000
            (offset OR flag) < span
```

All calculations use unsigned 64-bit values. Each possible end is a 32-bit length
added to the base or the unaligned address. The alignment mask preserves the upper
32 bits. Thus the span is less than 2³³ bytes, even if the addition wraps.
When an end wraps past zero, bit 63 changes from one to zero. The flag then forces
a miss. A normal crossing from zero to one in bit 63 remains valid. An address
below a valid base gives an unsigned offset at least as large as the span.

This removes one comparison of the requested address at each matched site. It adds
arithmetic and bit operations. The comparison that selects the smaller end remains.
The number of entries searched stays the same. A driver can change the instruction
sequence again when it compiles the module.

The [test](../../gpu/vk/tests/shader/turnip_vertex_range.cpp) interprets the generated
instructions. It compares their result with the original predicate for 37,584 inputs.
It includes empty ranges, the first and last byte, both sides of bit 63, overflow,
and random lengths and alignment masks. Of 17,300 unique vertex modules on the
handheld, 1,004 changed. All changed modules passed SPIR-V validation.

### Stationary Market range test

We used the [stationary test settings](#stationary-market-test) above with a separate
private profile for each launch. A used `RX_VK_TURNIP_VERTEX_RANGE=0`. B used `1`.
We warmed B with synchronous pipeline creation in a separate run. We kept the
handheld preset, Snapdragon GSR 2, 1536 × 864 picture and the original quality settings.

After warm-up we removed the warm-up overrides. A1 completed at 16.56 FPS. During
B1 Linux ran out of memory and killed a Steam helper and the game. The queue also
reported a build outside the queue. This does not establish what caused the failure.
We excluded both launches from the comparison.

For the retry we used the following additional values in **both** modes. These disable
the capture arena and the preparation of capture buffers, compile pipelines synchronously
and limit the number of allocator arenas. A monitor stopped the test if available memory
stayed below 450 MiB for four samples at half-second intervals.

```ini
RX_VK_CAP_ARENA_MB=0
RX_VK_CAP_READY=0
RX_VK_SYNC_PIPELINES=1
MALLOC_ARENA_MAX=2
```

B2 started measuring while the memory stall average was still high. From the next
launch we allowed up to 70 extra seconds after the 45-second warm-up for that average
to fall to 1% or less. Check every 120-present interval against the queue samples.
Reject an interval with CPU stalls above 20%, memory stalls above 1%, I/O stalls
above 10%, other work, missing draws, pipeline waits or shader translation.

### Result of the range test

**Keep the range switch off.** The new shader removed comparisons but took more GPU time.
An offline count on the device found 96,159 fewer unsigned comparisons in the 1,004
changed SPIR-V modules. Of these modules, 827 lost 96 comparisons each, 129 lost 95 and
48 lost 94. This is a count across the cache. It does not measure instructions per frame.

B2 averaged 15.99 FPS. Only two of its intervals passed the pressure checks.
We excluded the whole run and repeated B. The four retained 63-second samples
passed the pressure checks. The queue reported memory stalls outside the measured
intervals for A2 and A3. Each GPU clock sample was 1050 MHz. Each measured sample had
zero missing draws, pipeline waits and shader translations.

| Run in order | Mode | Frames | FPS | P99 ms | Minimum available MiB |
|---|---|---:|---:|---:|---:|
| A2 | Original | 1037 | 16.470 | 79.57 | 1764 |
| A3 | Original | 1043 | 16.556 | 78.02 | 1750 |
| B3 | One comparison | 1022 | 16.238 | 79.18 | 2082 |
| B4 | One comparison | 1027 | 16.300 | 78.51 | 1903 |

We matched 12 pairs of 120-present intervals within 0.5% of the smaller draw count.
Each interval occurs once. The retained controls ran first, so changes over time
can affect the comparison. The intervals from a run are not independent.

| Mode | Draws/frame | Dispatches/frame | FPS | GPU ms/frame | P99 ms |
|---|---:|---:|---:|---:|---:|
| Original | 2540.3 | 150.0 | 16.543 | 52.092 | 78.52 |
| One comparison | 2544.8 | 149.4 | 16.297 | 53.017 | 78.45 |

The test was slower in 11 of 12 pairs. FPS fell 1.49%. GPU time rose 0.925 ms per frame.
The extra subtraction and wrap guard can cost more than the removed comparison.
We did not measure the native instruction sequence. This test leaves the cost of
visiting each table entry open.

The bridge captured two 1280 × 720 screenshots per run after timing. The game picture
remained 1536 × 864. The mean absolute difference per colour channel on a 0–255 scale
was 3.43 between modes and 3.22 between different runs of the same mode. The scene
was animated. These checks do not prove identical pixels. The private runtime's
original renderer matched its previous checksum after the tests.

## Skip searches for empty vertex buffers

Set `RX_VK_TURNIP_VERTEX_SKIP=1` to test this change on the Adreno 830
(`5143:44050000`) with Turnip. The default is off. This switch takes priority
over the pair and range tests. It changes the SPIR-V copy sent to the driver.
The program cache keeps the original module.

The shader reads the four descriptor lengths before it tests an address.
The lengths come from the bound storage buffers. A size of zero in the game's
table can mean a bare pointer, so that size alone cannot prove a miss.

```text
Read four bound lengths and combine them with bitwise OR
  |
  +-- zero ----> continue after all four entries
  |
  +-- nonzero -> test the original entries in order
                   +-- hit  -> return the first matching value
                   +-- miss -> continue after all four entries
```

For a zero bound length the upper limit is at most the aligned base. The
address must be at least the base and below the limit. No address can pass
both tests. For a group with a match early in the search, the guard can
read more lengths than the original shader. Each group also adds three OR
operations, a comparison and a branch.

The rewrite applies to complete groups of four unsegmented vertex loads with
constant descriptor indices. It keeps stores, tails, other shader stages
and the fallback search unchanged. The unit test covers all 16 combinations
of empty and nonempty buffers. On the handheld, 1,004 of 17,300 distinct
cached vertex modules changed. All 1,004 passed SPIR-V validation. The
12,048 guards cover 48,192 static entries. These counts do not measure how
often the shader took the empty path.

### Stationary Market test for empty buffers

We used one uncommitted ARM64 renderer for both modes. A disabled the skip
switch and B enabled it. The pair and range switches stayed off. We used the
[stationary settings](#stationary-market-test) and the memory limits and
pressure checks from the [range test](#stationary-market-range-test). We
warmed B separately. Each launch used a fresh copy of the same profile.
We kept 1536 × 864, Snapdragon GSR 2 and the same quality settings. Dynamic
resolution and frame generation stayed off.

### Result of the empty buffer test

Keep the switch off. The Adreno 830 with Turnip (Mesa 27.0.0-devel) was
slower with the change in all 14 matched intervals.

| Launch order | Skip | Frames in 63 s | FPS | P99 ms | Minimum available MiB |
|---|---|---:|---:|---:|---:|
| A1 | Off | 1045 | 16.582 | 77.32 | 1703 |
| B1 | On | 968 | 15.375 | 85.37 | 1662 |
| B3 | On | 975 | 15.487 | 84.24 | 1698 |
| A2 | Off | 1044 | 16.572 | 77.03 | 1688 |

The memory guard stopped B2 before timing. B3 replaced it. The queue reported
memory stalls for B3 outside the sample. All four samples passed the pressure
checks. Each GPU clock sample was 1050 MHz. There were no missing draws,
pipeline waits or shader translations in the samples. The median of the two
run averages was 16.58 FPS off and 15.43 FPS on.

We paired complete 120-present intervals within 0.5% of the smaller draw
count. Each interval occurs once. Intervals in a run are not independent.

| Skip | Draws/frame | Dispatches/frame | FPS | GPU ms/frame | P99 ms |
|---|---:|---:|---:|---:|---:|
| Off | 2544.4 | 151.1 | 16.587 | 52.036 | 77.38 |
| On | 2548.2 | 150.8 | 15.422 | 56.550 | 84.87 |

FPS fell 7.02%. GPU time rose 4.51 ms per frame. The test measures the net
cost of the guard and the work it saves. It cannot separate the cost of
reading lengths early from the cost of the new branches. For a further
test, measure empty groups at descriptor bind time before adding work to
each vertex.

The handheld compared two 1280 × 720 bridge images per launch after timing.
The mean absolute difference per colour channel (0–255) was 2.78 between
modes and 2.30 between different runs of the same mode. Animation prevents
a pixel equality check. The test renderer was detached after the last run.

## Vertex table occupancy at descriptor binding

Use `RX_VK_LOG_VERTEX_TABLES=1` for diagnosis. The default is off. This switch
does not change shader code, descriptor contents or graphics settings.
It records the final handles in each unsegmented 16-slot storage table for
a vertex stage that uses global memory. The counter runs in
`build_descriptors` after the lookup cache and the full binding path join.
A non-null handle sets its bit. Bit 0 represents slot 0. A null handle with
`VK_WHOLE_SIZE` still counts as empty.

The log groups builds by process-local program number, binding, write flag
and occupancy mask. Run the analysis separately for each launch. Give it
the steady-clock start time in nanoseconds and the sample length in seconds.
Keep the logs and results on the game device.

```sh
python3 -I scripts/profiling/vertex_tables.py longshot_log.txt "$start_ns" 63
```

Only complete reporting periods inside the sample count. Each period starts
with a table build and closes at the next build at least one second later.
A reused descriptor set adds no new build. A table build can serve many
vertices or no vertices. These counts cannot establish how often a shader
reaches the table after earlier searches, or how much GPU time it takes.

### Which searches can be removed

For a shader that caps each entry at its bound length, a null descriptor
has length zero. The end is at most the base, so the entry cannot match.
Select a vertex variant without the table search only when the actual
descriptor set proves that all entries of the affected table are null.
A single decision can cover all 16 entries.

```text
Final vertex descriptors, including any reused set
  |
  +-- all table entries null and length checks verified
  |     -> keep individual buffer checks, go directly to the miss path
  |        if those checks fail
  |
  +-- any entry bound, unknown state or variant unavailable
        -> keep the full search
```

The selection must agree with the descriptors at draw time. Carry the
decision with a reused set. Include it in the pipeline variant key and
choose the original pipeline if the short variant is unavailable. Preserve
the order of individual buffers, other tables, fallback reads and all writes.
A program number from a recording cannot prove that a table stays empty on
a future draw. This diagnostic leaves the original searches in place.

### Market occupancy result

Two stationary Market samples on the Adreno 830 with Turnip Mesa
27.0.0-devel had **27,172 table builds and zero bound slots**. All 434,752
slot observations were null. All tables were read-only. Each run saw 17
distinct program and binding pairs in the sample. The only mask was
`0x0000`. Slots 0 through 15 are candidates for removal together.

| Launch | Complete periods | Seconds covered | Table builds | Null slots | Bound slots |
|---|---:|---:|---:|---:|---:|
| B4 | 61 | 62.49 | 13,630 | 218,080 | 0 |
| B5 | 60 | 61.62 | 13,542 | 216,672 | 0 |

We enabled only the diagnostic among the vertex experiments. We used the
[stationary settings](#stationary-market-test) and the memory guard from the
[range test](#stationary-market-range-test). Each 63-second sample kept the
1536 × 864 picture, Snapdragon GSR 2, handheld preset and original quality
settings. Dynamic resolution and frame generation stayed off. The GPU clock
samples were 1050 MHz. No draws were missing. There were no pipeline waits
or shader translations in the samples.

Two earlier launches timed out during loading. We extended the loading
timeout. B3 reached Market but I/O stalls peaked at 43.07% in the sample.
We excluded it. Downloads stopped during B4 startup. The queue reported
pressure outside the B4 and B5 samples. Inside both samples, CPU stalls
peaked below 18%, memory stalls were zero and I/O stalls peaked at 0.04%.
Across all complete reporting periods of B4 and B5, including loading
and travel, all 52,435 table builds were empty. These include the Market
samples. The original renderer was restored and verified after the tests.

The [four-entry guard](#result-of-the-empty-buffer-test) still reads the
lengths in each vertex invocation that reaches the group. The next test
should select a variant that omits the entire empty table before execution.
The binding data give no reason to remove individual buffer checks or the
fallback. No speed gain was measured by this diagnostic.

## Short vertex pipeline for empty tables

Set `RX_VK_TURNIP_VERTEX_SHORT=1` on an Adreno 830 with Turnip and null
descriptor support. Leave the pair, range and skip experiments off. The
short switch is off by default. It leaves the original program cache,
pipeline and descriptor layout intact.

At descriptor build time, the renderer records set-zero binding numbers for
read-only 16-entry vertex tables with **all** handles null. It checks final
handles after the memo and ordinary paths join. A bound handle disqualifies
that table even when its declared size is zero. Bindings above 63 and
segmented tables are ineligible. A reused graphics set carries its own
mask because a compute dispatch can overwrite the descriptor writer.

```text
Draw with a ready graphics pipeline
  |
  +-- no proof of an empty table ----------> original pipeline
  |
  +-- mask of empty table bindings
        |
        +-- first use ---------------------> queue one build, use original
        +-- pending or failed -------------> original pipeline
        +-- required table has a buffer ---> original pipeline
        +-- all required tables empty -----> ready short pipeline
```

A worker reads a copy of the vertex SPIR-V. It verifies
the descriptor set, binding, constant subscript and length-capped load
pattern. A null descriptor gives a bound length of zero. The end of the
range cannot exceed the base, so the load cannot match. Remove consecutive
groups of four such checks and continue in the preceding block. Keep
individual buffer checks, other bindings, stores and the original miss
path. There is no new length test or branch in the shortened shader.

The ordinary pipeline entry has one extra slot for the first eligible mask.
The worker publishes the handle only after a successful build. Each draw
must prove that every table in that first mask is still empty. Additional
empty tables are safe because the shader still checks them. A missing
module, unsupported pattern or failed build leaves the original pipeline
selected. Mesh, ray tracing and segmented variants stay on their
original paths. The additional pipelines consume memory for the session.

### Short variant validation

On the handheld we applied the rewrite to all eligible set-zero bindings
below 64 for offline validation. Of 17,300 distinct cached vertex modules,
1,004 changed. The rewrite removed 48,192 static load checks. All changed
modules passed SPIR-V validation. In play the renderer limits the rewrite to
the bindings proved empty for the draw. The unit tests cover a complete
table, an unmatched binding, a different descriptor set, a dynamic index,
a value used later, the original miss return and a non-vertex shader.

### Market result for the short vertex pipeline

This test used the earlier synchronous build.

Stationary Market on Adreno 830 with Turnip Mesa 27.0.0-devel ran **10.6%
faster** with the short pipeline in the matched intervals. We tested the
same uncommitted ARM64 renderer with the switch off (A) and on (B). We
warmed B separately and excluded that launch. Each launch used the same
save in a fresh profile. We kept the [stationary settings](#stationary-market-test),
1536 × 864 picture, Snapdragon GSR 2, handheld quality preset, dynamic
resolution off and frame generation off. Both modes used the [range test
memory controls](#stationary-market-range-test) and synchronous pipelines.

| Order | Short | Frames in 63 s | FPS | P99 ms | Minimum available MiB |
|---|---|---:|---:|---:|---:|
| A1 | Off | 1014 | 16.097 | 81.67 | 1398 |
| B1 | On | 1114 | 17.687 | 75.66 | 1481 |
| B2 | On | 1122 | 17.803 | 75.90 | 1443 |
| A2 | Off | 1009 | 16.016 | 84.35 | 1231 |

The median of the two launch averages was 16.06 FPS off and 17.74 on.
Each enabled launch reported 24 short pipelines, 48 removed load entries
per pipeline and at least 20,000 selections across the launch. Neither
control reported a selection. We verified the switch in each log.

The queue reported stalls outside the timed samples. Within the four
samples the peak stalls were 18.29% CPU, 0.04% memory and 0.36% I/O.
All samples passed the pressure checks. GPU clock samples were 1050 MHz.
There were no missing draws, pipeline waits or shader translations in the
timed samples. The test measures warm performance. First-use compilation
can still delay a frame.

We matched 14 pairs of complete 120-present intervals within 0.5% of the
smaller draw count, each interval used once. All pairs favoured the short
pipeline. Intervals in a launch are not independent.

| Short | Draws/frame | Dispatches/frame | FPS | GPU ms/frame | P99 ms |
|---|---:|---:|---:|---:|---:|
| Off | 2542.4 | 150.4 | 16.041 | 52.364 | 83.19 |
| On | 2541.6 | 148.6 | 17.746 | 47.950 | 76.17 |

GPU time fell 4.414 ms per frame. It still exceeds the 33.33 ms budget
for 30 FPS. The change remains opt-in pending checks in other areas and
during transitions to nonempty tables.

After timing, the bridge took two 1280 × 720 images per launch. The game
picture remained 1536 × 864. On the handheld, the mean absolute difference
per colour channel (0–255) was 2.31 between modes and 2.47 between different
runs of the same mode. The scene was animated. This check cannot prove
pixel equality. A filesystem space error interrupted restoration after B1.
We restored the original private renderer before B2 and verified its file
identity again after A2.

### Background build on 22 December 2026

We tested the uncommitted renderer based on `3886c8af1` on the Odin 3
with Armada Linux, Adreno 830 and Turnip Mesa 27.0.0-devel. We did not
change Mesa. We used the stationary child Market test above, the same
save snapshot, the handheld preset and Snapdragon GSR 2 at 1536 × 864.
Dynamic resolution and frame generation were off. Both modes used
`RX_VK_SYNC_PIPELINES=1` for ordinary pipelines, `RX_VK_PRECOMPILE=0`,
`RX_VK_CAP_ARENA_MB=0`, `RX_VK_CAP_READY=0` and `MALLOC_ARENA_MAX=2`.
The optional short pipeline has its own background job.

We ran the same renderer four times. Only `RX_VK_TURNIP_VERTEX_SHORT`
changed. We waited at least 45 seconds in Market, checked five seconds
of settled play and measured 63 seconds per launch.

| Run | Short | FPS | P99 ms | Minimum available MiB |
|---|---|---:|---:|---:|
| A2 | Off | 15.888 | 86.19 | 1301 |
| B1 | On | 17.787 | 75.76 | 1472 |
| B2 | On | 17.722 | 76.20 | 1344 |
| A3 | Off | 16.022 | 83.07 | 1485 |

A1 stopped before launch when the filesystem refused a rename. We used
the existing test cache on internal storage for all four completed runs.
The queue reported pressure outside the samples. All four timed samples
passed the pressure checks. GPU clock samples were 1050 MHz. No timed
sample had missing draws, pipeline waits or shader translation.

We matched 14 pairs of complete 120-present intervals within 0.5% of
the smaller draw count. Each interval was used once. All pairs favoured
the short pipeline. Intervals in a launch are not independent.

| Short | Draws/frame | FPS | GPU ms/frame | P99 ms |
|---|---:|---:|---:|---:|
| Off | 2538.6 | 15.968 | 52.686 | 83.630 |
| On | 2542.0 | 17.766 | 48.021 | 75.751 |

Skipping searches increased FPS by 11.3% and reduced GPU time by
4.665 ms per frame. GPU time alone still exceeds 33.33 ms for 30 FPS.
This comparison includes the existing shader optimization.

Two images per run were compared on the handheld. Mean absolute RGB
channel difference on a 0–255 scale was 2.45 within modes and 2.54
between modes. Animation limits the precision of this check.

### Earlier synchronous renderer compared with the worker

Two further launches used the earlier short renderer with the switch on.
Both 63-second samples passed the pressure checks. These launches followed
the four runs above. They were not interleaved with the worker runs.
We matched their 16 complete intervals to all 16 worker intervals. This
comparison includes two more worker intervals than the off/on comparison.

| Short pipeline build | Draws/frame | FPS | GPU ms/frame | P99 ms |
|---|---:|---:|---:|---:|
| Synchronous | 2546.9 | 17.770 | 48.044 | 76.200 |
| Background | 2543.6 | 17.752 | 48.044 | 75.842 |

The 0.1% FPS difference is within the spread. The worker lets a draw use
the original pipeline during compilation. It gave no measurable increase
in steady FPS over the earlier short pipeline. See the [camera test](vertex-transitions.md#background-worker-camera-test-on-22-december-2026).

### Partially filled tables and page reads on 22 December 2026

Keep `RX_VK_TURNIP_VERTEX_SHORT=1` for both tests. Two new switches are
off by default. They apply only to the short vertex pipeline.

- `RX_VK_TURNIP_SPARSE_READ=1` also checks the first partially filled
  read-only table with 16 slots and a binding number below 64. Remove
  searches for null slots. Keep the order of the other searches. Each
  pipeline has at most one short variant. If a skipped slot becomes
  bound, use the original pipeline.
- `RX_VK_TURNIP_PAGE_READ=1` reserves 16 zero bytes at the end of the
  page table. For a matching read, select the page address on a hit or
  the zero bytes on a miss. This removes the inner branch. The address
  limits, table check and page boundary check stay in place. Stores and
  atomic operations do not change.

#### Stationary Market

Use the same Odin 3 and Mesa build as above. Keep 1536 × 864, Snapdragon
GSR 2 and a GPU clock of 1050 MHz. Switch both options off, on, on and
off in that order. Each launch had at least 45 seconds of warm-up and a
63-second sample. One log rotation failed before launch. The replacement
run used the same settings. The queue reported memory pressure on two
jobs outside the samples. All four samples passed the pressure checks.
There were no pipeline waits, translations or omitted draws in the samples.

Match 120-frame intervals by draw count within 0.5%, without reuse.
The 17 pairs gave 2,040 frames per mode.

| New options | Draws/frame | FPS | GPU ms/frame | P99 ms | Frames over 100 ms |
|---|---:|---:|---:|---:|---:|
| Off | 2545.4 | 18.038 | 47.729 | 74.318 | 1 |
| On | 2543.9 | 18.189 | 47.388 | 73.694 | 0 |

The new options gave 2.4% more FPS than the earlier 17.77 FPS and
0.8% more than the fresh control. The whole samples gave 18.16 and
17.90 FPS with both options off and 18.22 and 18.15 FPS with both on.
The change is smaller than the variation between control launches.
The intervals in one launch are not independent tests.

The two launches with both options on changed 72 and 75 page reads
in 24 and 25 pipelines. These are counts at build time. Neither launch
built a short pipeline for a partially filled table. The mean absolute
RGB channel difference was 2.79 within modes and 2.98 between modes
on a scale of 0 to 255. This check includes animation.

#### Controlled test with one bound slot

A separate test renderer bound one byte of the zero buffer at slot 15
in otherwise empty read-only tables. One byte cannot supply a complete
4, 8 or 16 byte element. This tests searches that miss. It does not test
a successful read from that slot. Keep the page option off. Change only
the sparse option in the same four-launch order. The queue reported
pressure outside the timed samples. All four samples passed the same
checks. There were 15 matched intervals per mode.

| Sparse option | Draws/frame | FPS | GPU ms/frame | P99 ms |
|---|---:|---:|---:|---:|
| Off | 2538.6 | 16.057 | 52.460 | 83.000 |
| On | 2537.4 | 17.819 | 47.893 | 75.400 |

The two launches with the option on built 20 and 24 short pipelines.
Each removed 45 searches across three read helpers. All 15 pairs were
faster. FPS increased by 11.0% and GPU time fell by 4.567 ms per frame.
This gain applies to the controlled test only.

The last control launch failed to save images after timing ended.
For the six available images the mean absolute RGB channel difference
was 2.75 within modes and 2.63 between modes. The test binding is absent
from the normal renderer. Keep both options off by default until a scene
with readable slots and further page tests show a repeatable gain.

## GPU work after the short vertex change

On 22 December 2026 we tested the renderer from `1379bd14d` on the
Odin 3 with the same Market snapshot and camera. Keep the short vertex
switch on. Keep the sparse and page options off. Use the same settings
as in the [stationary test](#stationary-market) above. The only changes
are the diagnostics and the resolution test below. All data files stay
on the device.

### GPU time by task

With timing off, the two control launches above gave 18.04 FPS and
47.73 ms of GPU work per frame. The main thread used about 8.65 ms
of CPU time and spent 46–47 ms blocked per frame. There was no frame
pacing delay. The CPU and GPU can work at the same time.

Set `RX_VK_PERF_LINES=1`. Run with `RX_VK_PASS_TIMING=1` for passes
and then `2` for programs. The last two 600-frame reports at each
setting gave the same graphics share to one decimal place. These
are the last reports. The timestamps delay later commands. Use the
figures to rank tasks. Do not add program times to pass times.

| GPU task | Pass timing (ms/frame) | Share | Program timing (ms/frame) |
|---|---:|---:|---:|
| Graphics passes | 33.62 | 68.4% | 39.19 |
| Compute dispatches | 8.15 | 16.6% | 8.22 |
| Mesh fallback | 3.36 | 6.8% | 3.36 |
| Snapdragon GSR 2 | 1.12 | 2.3% | 1.14 |
| All timed work, including other commands and gaps | 49.17 | 100% | 54.84 |

The 63-second samples gave 17.21 and 15.35 FPS respectively. Both
passed the pressure checks at 1050 MHz. Neither had pipeline waits,
shader translation or omitted draws. The queue reported CPU stalls
outside the samples.

The five most expensive graphics entries all used a 1536 × 864 colour
target and depth. They took 14.25 ms together with pass timing. The
largest compute dispatch took 2.11 ms once per frame. Mesh fallback
ended and reopened about 36.5 passes per frame. The [earlier batching
test](README.md#other-experiments-and-next-measurement) saved pass
ends but gave little repeatable benefit.

### Which draws to investigate

Rank programs by GPU time in the final report with program timing.
The same programs formed the top ten in two successive reports.
The first five took 9.03 ms and the first ten took 14.44 ms per frame.
Ranks 2, 3 and 6 used the same cached vertex shader and different
fragment shaders. Together they took 5.34 ms in about 64 draws.
These times include all GPU work for the draws. Sharing a vertex
shader does not establish that the vertex stage limits them.

For the diagnostic runs, turn off both timing switches. Use
`RX_VK_SKIP_FILE` only in a private profile. Allow three seconds after
each change and measure for 16 seconds. Restore all draws between
groups of tests and at the end. Compare only within each launch.
The file check adds CPU work. **Omitting draws changes the image and
can change later work.** These results are not playable improvements.

Rank 1 issued about 741 draws per frame. Omitting it twice reduced
the average from 17.67 to 8.98 FPS. Omitting ranks 1–5 gave 9.69 FPS
and about 2,968 draws per frame, up from 2,560. This is consistent
with loss of visibility rejection. The test does not identify the
mechanism. Keep rank 1 active.

The second launch kept rank 1 active. The order was all draws, three
omitted, nine omitted, all, six omitted, all, nine omitted, three
omitted, all. The table uses only windows that passed the pressure
checks. GPU time uses complete 120-frame intervals inside each window.

| Omitted ranks | Windows | FPS | GPU ms/frame | GPU time saved (ms) |
|---|---:|---:|---:|---:|
| None | 4 | 17.66 | 48.32 | — |
| 2, 3, 6 | 1 | 19.86 | 42.90 | 5.42 |
| 2, 3, 5, 6, 9, 10 | 1 | 21.18 | 40.10 | 8.22 |
| 2 through 10 | 1 | 22.85 | 36.95 | 11.37 |

The second nine- and three-program windows reached 20.02% and 20.46%
CPU pressure. Both exceeded the 20% limit. Those windows gave 22.70
and 19.76 FPS. No window had pipeline waits or shader translation.
The changes include the effect on later passes. The groups overlap.
Do not add the savings.

### Sensitivity to render resolution

With all draws present and timing off, set `HOS_RES_SCALE=0.75` and
`HOS_RES_LOG=1`. The output stays at 1536 × 864. The override suppresses
the usual DRS status line, so the initial check failed after the run.
We verified the fixed scale and input and output dimensions in the log
and checked that the bridge reported dynamic resolution off.

We matched nine 120-frame intervals from one reduced-resolution launch
with the two earlier control launches by draw count within 0.5%.
These were separate launches in the same scene. There was no alternating
sequence for this test.

| Input | Draws/frame | FPS | GPU ms/frame | P99 ms |
|---|---:|---:|---:|---:|
| 1536 × 864 | 2549.2 | 17.91 | 47.91 | 76.01 |
| 1152 × 648 | 2548.4 | 19.37 | 44.06 | 69.45 |

With 43.75% fewer input pixels, FPS increased by 8.2% in the matched
intervals. Each pair was faster at the lower resolution. This test
changes image quality. It cannot isolate fragment shader time.

With pass timing on at 75% scale, graphics took 30.78 ms, compute
7.77 ms, mesh fallback 3.35 ms and GSR 2 0.83 ms in the last report.
The largest compute dispatch still took 2.14 ms. The two final reports
put graphics at 67.8%. Both resolution samples passed the pressure
checks at 1050 MHz. The full jobs had pressure warnings during other
parts of the runs.

### Next test

Start with ranks 2, 3 and 6. Identify the shared vertex module on the
device from the program timing report and the local program cache.
Check for repeated vertex buffer and address calculations across the
three programs. Measure one change at full resolution with all draws
present. Compare images and GPU time with timing off. If vertex work
does not explain the cost, test the fragment stages of those draws.
The largest compute dispatch is a separate target. Its cost changed
little with resolution.

## Shared vertex shader in ranks 2, 3 and 6

The follow-up tests cover [pipeline creation order](pipeline-executables.md),
[private memory use](market-private-memory.md) and
[early preparation of short vertex pipelines](market-short-preparation.md).

**Keep uniform reuse off.** Both tests reduced FPS at full resolution.
The program ranks refer to the profile above. All three programs used
identical cached vertex SPIR-V. The entry function had 133 plain uniform
loads from 59 distinct constant addresses. The 72 calls to global read
helpers had distinct address operands. This does not prove that the
addresses differ at run time. We kept those calls intact.

The experiment replaces a repeated constant-index access chain and
uniform load with a copy of the earlier result in the same basic block.
It works on the driver's input copy. The stored module does not change.
Use `RX_VK_TURNIP_VERTEX_UNIFORM` on Turnip Adreno 830 with the three
comma-separated 16-digit program keys from the local program report.
Keep the keys on the device. Leave the variable unset for the control.

An initial unrestricted trial changed hundreds of modules and stopped
at the memory cutoff before measurement. We then selected only the
three programs for both experiments. Full-block reuse removed 74 loads
and 74 address calculations per module. The current source limits reuse
to 16 SPIR-V instructions from the original access chain. This removed
31 loads and 31 address calculations. The logs confirmed the expected
counts in exactly the three programs. These are static SPIR-V counts.
They do not measure memory transactions on the GPU.

### Stationary Market on Odin 3, 22 December 2026

Use the same settings as the previous GPU profile with all draws present.
Keep 1536 × 864 input and output and the short vertex variant enabled.
Leave the sparse and page experiments off. Run each build with reuse
off, on, on and off. Warm each launch for at least 45 seconds. Measure
63 seconds with pass timing off. Match 120-frame intervals by draw count
within 0.5%, without reuse. The queue reported pressure outside the
samples. All eight timed samples passed the pressure checks at 1050 MHz,
with no pipeline waits, shader translation or omitted draws.

| Reuse limit | Mode | Pairs | Draws/frame | FPS | GPU ms/frame | P99 ms |
|---|---|---:|---:|---:|---:|---:|
| Whole block | Off | 14 | 2540.6 | 17.796 | 47.871 | 75.360 |
| Whole block | On | 14 | 2541.7 | 16.166 | 52.236 | 83.284 |
| 16 instructions | Off | 16 | 2546.6 | 17.695 | 48.006 | 75.833 |
| 16 instructions | On | 16 | 2538.9 | 16.127 | 52.144 | 84.001 |

All 30 pairs were slower with reuse. FPS fell by 9.2% with whole-block
reuse and 8.9% with the shorter limit. The intervals in a launch share
the same process and are not independent launches.

Two more launches with program timing on measured whole-block reuse
and its control. In the last two 600-frame reports, the three programs
together took 5.32 and 5.35 ms with reuse off and 9.64 and 9.69 ms with
it on. The increase accounts for nearly all the extra GPU time. We did
not measure register use or spills. These results cannot identify the
compiler or hardware mechanism.

For each version we scanned 17,300 cached vertex modules on the device.
The validator accepted all 1,367 modules changed by each rewrite.
The bridge failed to save the whole-block images. For the shorter test,
we compared game window captures on the device. Mean absolute RGB
channel difference was 2.43 within modes and 3.13 between modes on
a scale of 0–255. Repeated captures within a launch can show the same
frame. This check does not establish image equivalence.
