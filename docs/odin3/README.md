# Odin 3 on Armada OS — December 2026 Turnip tests

Last updated 24 December 2026. Target hardware was an AYN Odin 3 running ARM64 Linux with Mesa Turnip
27.0.0-devel. Keep the handheld preset and the fixed **1536 × 864** game picture. Gamescope reported a
1920 × 1080 display. Use the game picture to check the render resolution.

## Start here

See the [Castle Market long view](market-long-view.md) for the 4.3.0 measurements.

**Use the [Odin 3 defaults](#odin-3-defaults) for the handheld profile.** The current renderer
selects them on Turnip with Adreno 830 device ID `5143:44050000`. The earlier recorder tests below
used a different build. Direct recording cost FPS in Kokiri Forest on that build.

**Repeat the measurements on a new build before changing a default.** The recorder tests used a local
renderer with the experimental Turnip vertex bounds rewrite enabled in both arms. A player later reported
that the game failed with the test renderer and the rewrite enabled. Restoring the previous renderer and
environment file restored play. The rollback changed both files, so it did not isolate the cause.
The recorder results describe the earlier build. The [Market regression tests](#market-regression-tests)
used separate builds after the vertex rewrite was removed.

| Commit | What changed |
|---|---|
| `f5af0f030` | Updated render pass test fixtures and mesh fallback checks. |
| `e9433985c` | Removed the vertex shader rewrite, its tests and the dependent length and 32-bit variants. |
| `361975b72` | Added optional Turnip attachment discard and mesh pass batching. Both default to off. |

Remove `RX_VK_TURNIP_VERTEX_BOUNDS`, `RX_VK_TURNIP_VERTEX_DEFER_LENGTH` and
`RX_VK_TURNIP_VERTEX_WORDS32` from old test scripts and launch files. The [switch table](../../gpu/vk/switches.def)
retains their names only to warn about obsolete settings. Old scripts that require a vertex patch count
in the log will reject a correct build.

## Recorder results

Each row compares a separate set of runs. A used threaded recording with `PARTS=1` and `SLOT_BEGIN=1`.
B changed only the switch shown. The FPS change is relative to A. Lower P99 frame time is better.

| B setting | Scene | Matched pairs | FPS A → B | Change | P99 ms A → B |
|---|---|---:|---:|---:|---:|
| `RX_VK_RECORDER=off` | Market | 7 | 28.40 → 31.07 | +9.4% | 164.29 → 79.32 |
| | Kokiri Forest | 12 | 39.77 → 38.20 | −4.0% | 36.79 → 39.19 |
| | Hyrule Field | 19 | 33.07 → 34.02 | +2.9% | 38.83 → 41.36 |
| `RX_VK_RECORDER_PARTS=0` | Market | 5 | 28.54 → 30.76 | +7.8% | 154.80 → 88.85 |
| | Kokiri Forest | 13 | 39.17 → 36.49 | −6.8% | 35.24 → 38.41 |
| | Hyrule Field | 13 | 32.46 → 34.28 | +5.6% | 38.85 → 39.57 |
| `RX_VK_RECORDER_SLOT_BEGIN=0` | Market | 14 | 28.36 → 28.42 | +0.2% | 166.30 → 165.72 |
| | Kokiri Forest | 21 | 37.36 → 37.20 | −0.4% | 38.14 → 38.22 |
| | Hyrule Field | 16 | 32.73 → 32.41 | −1.0% | 39.09 → 39.13 |

In Market, `PARTS=0` reduced frames over 100 ms from 29 to 6 out of 600 per mode. Frames over 50 ms
increased from 72 to 90. A player saw no clear improvement in normal Market play. Stationary runs had
about 2,860 draws per frame with threaded recording and 2,560 with direct recording. No intervals met
the matching limit there. Do not apply the camera pan results to that stationary view.

## Repeat the comparison

1. Use the [development queue and measurement procedure](../dev/developing.md#measure-a-change).
   Use one renderer, one driver, the same save snapshot and a private copy of the warm cache. Use
   a temporary profile. Keep game data, saves, caches and frame traces on the handheld.
2. Verify the handheld preset, Snapdragon GSR 2, fixed 1536 × 864, dynamic resolution off and frame
   generation off. Set the following baseline explicitly. The previous rollback restored a launch file
   that had `RX_VK_RECORDER_PARTS=0`. Check the active values in the log on every launch.

   ```ini
   RX_VK_RECORDER=thread
   RX_VK_RECORDER_PARTS=1
   RX_VK_RECORDER_SLOT_BEGIN=1
   RX_VK_BATCH_FALLBACK=0
   RX_VK_FALLBACK_OVERLAP=0
   RX_VK_FALLBACK_LATER_PHIS=10000
   RX_VK_TURNIP_CLEAR_DISCARD=0
   RX_VK_TURNIP_PASS_BATCH=0
   RX_VK_FRAME_TRACE=1
   ```

3. Use the child character. Pan the camera with constant right-stick input. Set X to 1.00 in Market
   and 0.42 in Kokiri Forest and Hyrule Field. Set Y to zero. Use normal game speed. Run A–B–B–A in
   Market and the forest, and B–A–A–B in the field. Restart between runs.
4. Warm up for at least 45 seconds. Measure 63 seconds after the scene settles. Reject runs with
   missing draws, pipeline waits or shader translation in the measured interval. Sample the GPU clock
   every two seconds. It stayed at 1050 MHz in these tests. Check queue pressure and repeat the analysis
   without intervals with pressure warnings.
5. Match complete 120-frame intervals within each scene by the logged mean draws per frame. Use each
   interval once. Limit the difference to 0.5% of the smaller count. Maximize the number of pairs,
   then minimize the total draw-count difference. Calculate FPS from the mean frame time of all matched
   frames in each arm. Check dispatches, passes and barriers too. Equal draw counts can include different
   camera angles and GPU work. Multiple intervals from one run share the same conditions.

For manual Steam tests, back up the renderer and active environment file first. The installed shortcut
used `config/longshot_env.txt`. A profile environment file can override it. See the
[file search order](../dev/reference/switches.md#longshot_envtxt). Launch through Steam for controller
input. The SSH launch displayed the game but failed to deliver controller input. The restored Mesa cache
skipped startup shader preparation on the test build.

## Market regression tests

The update from `d90d6ce1b` to `76783b2e6` included changes after the v4.2.0 tag.
One of these, `f8ad198ae`, added a texture streaming queue. Disabling the queue did
not recover the lost frame rate in the Market camera test.

Use the [camera test](#repeat-the-comparison) with `RX_VK_RECORDER_PARTS=0` for both
builds. On 21 December the GPU ran at 1050 MHz. Each run used a private profile,
the same save snapshot and a warm cache. The texture and Vulkan rollback tests
passed the pressure checks during each 63-second sample. Some shader tests had
high system load during the sample. The shader tables exclude affected intervals.

### Texture streaming

On the current renderer, set `RX_VK_TEX_STREAM_QUEUE` to 1, 0, 0 and 1 in that order.
The four runs gave 22.78, 22.89, 22.76 and 22.75 FPS. The table uses the 13 pairs
of 120-frame intervals that met the 0.5% draw-count limit.

| Queue | Draws per frame | FPS | GPU ms per frame | P99 ms | Frames over 100 ms out of 1,560 |
|---|---:|---:|---:|---:|---:|
| On | 1,129.6 | 23.23 | 34.04 | 114.41 | 57 |
| Off | 1,130.6 | 23.27 | 34.15 | 113.47 | 58 |

Neither run with the queue on logged P1 demand or P2 registration activity.
The [renderer](../../gpu/vk/vk_texture.cpp) reports these counters every 300 frames
if either queue has received work. This test does not measure a burst of new
textures when the player enters an area.

### Other Vulkan changes in f8ad198ae

The second test used two renderers built from the same working tree at `7cf9d4d95`.
The experimental renderer reversed the Vulkan code changes in `f8ad198ae`. Both
used the same host, game, UI mods and build tools. The local Turnip multiply
experiment stayed off. The order was experimental, current, experimental.

| Renderer | Full runs, FPS | Matched FPS | Matched GPU ms per frame | Matched P99 ms |
|---|---|---:|---:|---:|
| Current | 22.85 | 23.24 | 34.34 | 115.37 |
| Without the Vulkan changes | 23.23, 23.11 | 23.18 | 33.96 | 119.43 |

Five pairs met the draw-count limit. Including the two queue-on controls from the
first test gave 13 pairs and changed the FPS difference from −0.06 to +0.20.
Neither comparison recovered the earlier frame rate. The tests leave the host,
UI and builder changes in the commit untested.

### Shader cache and startup

The original comparison changed two things. The older build used a restored
shader cache. The newer build used the default Mesa cache and prepared shaders
at startup. Both caches were warm. The [startup code](../../gpu/vk/vk_main.cpp)
skips preparation when it accepts a restored cache.

To separate these effects, use the same current executable and renderer for both
tests. Restore a compatible dump from that build into a private copy for the
second test. Verify the restore message in the log. With the default cache,
the renderer kept 2,309 mesh fallback programs ready before the title screen.
With the restored cache, it indexed the programs and loaded them when requested.

Two consecutive 63-second runs passed the load checks. The restored cache gave
24.97 FPS, a P99 frame time of 97.35 ms and nine frames over 100 ms. Returning
to normal startup gave 22.69 FPS, 118.49 ms and 67 frames over 100 ms.
The two runs had almost the same draw count per frame
(1,162 and 1,157).

For the comparisons below, keep only complete 120-frame intervals that pass the
pressure checks, including intervals from runs with pressure elsewhere. Match
each test separately against the four current-renderer controls with the queue
on and normal startup. Each row has its own control sample. FPS comes from the
mean time of the matched frames. The intervals in a run are not independent.

| Change from normal startup | Pairs | FPS, control → test | GPU ms per frame | P99 ms | Frames over 100 ms |
|---|---:|---:|---:|---:|---:|
| Restore the current build's cache | 13 | 22.66 → 24.82 | 34.95 → 31.67 | 118.16 → 98.21 | 67 → 10 |
| Keep the default cache and set `RX_VK_PRECOMPILE=0` | 9 | 23.43 → 25.70 | 33.31 → 30.56 | 112.69 → 99.72 | 41 → 10 |
| Skip mesh fallback loading at startup | 4 | 22.96 → 24.72 | 34.38 → 31.43 | 115.37 → 103.30 | 22 → 6 |

The last row used a test renderer. In [precompile_at_create](../../gpu/vk/vk_draw.cpp),
we changed only the `fallbacks` argument of
[program_cache_load_some](../../gpu/vk/vk_progcache.cpp) from true to false.
The log showed zero mesh fallback programs ready at startup. Other startup
preparation stayed on. Each of the four matched intervals ran faster.

### Mesh fallback compute pipelines

The standard renderer can delay the build of compute pipelines until the first
draw that needs them. Before this change, [fallback_build_later](../../gpu/vk/vk_draw.cpp)
did this on Turnip if a compute stage had more than 10,000 phi instructions. Use
`RX_VK_FALLBACK_LATER_PHIS` to change this limit. A value of zero disables the delay.

For this test, keep the default Mesa cache and startup preparation on. Each
run loaded 2,309 mesh fallback programs and 1,819 graphics pipelines. Only the
limit for the compute pipelines changed. The table shows separate comparisons
for two sessions. In the first session, use the four controls above. In the
second session, use the new default run between the two test runs.

| Session | Limit | Programs delayed | Pairs | FPS, default → test | GPU ms per frame | P99 ms | Frames over 100 ms |
|---|---:|---:|---:|---:|---:|---:|---:|
| First | 1 | 2,297 | 6 | 22.58 → 24.61 | 35.22 → 31.80 | 117.76 → 99.99 | 32 → 8 |
| Second | 1 | 2,297 | 7 | 25.48 → 27.87 | 34.33 → 31.20 | 161.05 → 88.13 | 37 → 4 |
| Second | 1,000 | 149 | 2 | 26.82 → 26.75 | 32.25 → 32.90 | 155.67 → 151.10 | 10 → 8 |

With the default limit, the renderer delayed 10 programs. With a limit of 1,
all 13 matched intervals ran faster. The queue reported memory and disk stalls
outside the three 63-second samples in the second session. All three samples
passed the pressure checks. The limit of 1 gave 26.80 FPS and 11 frames over
100 ms. The default gave 24.15 FPS and 76 frames over 100 ms. A limit of 1,000
gave 24.15 FPS and 67 frames over 100 ms. Only two intervals matched for this
last comparison.

This isolates the cost of building mesh fallback compute pipelines at startup.
The tests do not show why this affects GPU time later in play. A lower limit
can move compilation to the first draw. Check new areas for stalls and missing
objects when testing a cold cache. These tests measured a warm Market scene.

Both builds already had the restore check (`e45bb8058`) and the compute limit
(`f6bcd2e51`). Use the same startup path on both builds for a release comparison.
These tests cannot identify a change specific to the v4.2.0 tag.

## Odin 3 defaults

On ARM64 Linux the builder checks for `ayn,odin3` in the device tree.
Leave `config/longshot_env.txt` empty. The [launch defaults](../../builder/crates/build-core/src/game_env/odin3.rs)
enable threaded rendering, synchronous pipeline creation and short vertex
variants. They disable startup shader preparation. Capture spares, render
targets and textures use budgets of 64, 32 and 1536 MiB. Explicit switches
take priority. The saved profile controls resolution, GSR and foliage.
Leave `RX_VK_OCC_MIN_SAMPLES` unset for accurate visibility counts.
The [64-sample test](market-long-view.md) can hide parts of distant characters.
The installed profile uses **Auto (Market 60%)** for tree and bush
distance. This restores Auto in Kakariko and all other areas.
On a fresh Odin 3 install, Linux Setup sets the handheld profile to
1536 × 864 at 100%, GSR 2 and **Auto (Market 60%)**. It leaves
`config/longshot_env.txt` empty. A rebuild keeps existing settings.
For a separate profile, select the same menu options. Plain **60%** applies everywhere.

Optional local shader hints stay on the device in `config/odin3-pipelines.txt`.
On a fresh install, Setup copies them from
`~/.local/share/longshot-odin3/odin3-pipelines.txt` if available.
The three lines hold the address schedule, deferred programs and warm
pipelines in that order. Without this file the renderer uses normal discovery.

The [device policy](../../gpu/vk/device_policy.h) selects two defaults for Mesa Turnip
on Adreno 830 (`5143:44050000`). Other devices keep their previous defaults.

| Switch | Previous | New | Effect |
|---|---:|---:|---|
| `RX_VK_FALLBACK_LATER_PHIS` | 10000 | 1 | Build mesh fallback compute pipelines at first use if a compute stage has more than one phi instruction. |
| `RX_VK_RECORDER_PARTS` | 1 | 0 | With threaded recording, wait for the recorder at the end of each part. |

The Odin 3 launch defaults select the threaded recorder. The test profile used On.
The existing defaults for slot begin, fallback batching and fallback overlap already
matched the test profile. The slot begin switch only applies with parts enabled.
Shader preparation runs still build all the programs they reach.

To compare with the previous defaults on this build, put these lines in
`config/longshot_env.txt` and restart. Remove the lines to use automatic selection.

```ini
RX_VK_FALLBACK_LATER_PHIS=10000
RX_VK_RECORDER_PARTS=1
```

### Tests before the source change

Use the [camera test](#repeat-the-comparison) with a warm cache and normal startup.
Replace the baseline switches in step 2 with the settings below. Keep frame tracing on.
The GPU stayed at 1050 MHz. A used the previous defaults with no overrides. B set
the two new values with `RX_VK_RECORDER=thread`, `RX_VK_RECORDER_SLOT_BEGIN=1`,
`RX_VK_BATCH_FALLBACK=0` and `RX_VK_FALLBACK_OVERLAP=0`. C changed only the compute
limit to 1. The order was ABC then CBA in Forest, CBA in Field and BAC then AB in
Market. Each run used a private profile and the same save snapshot.

| Scene | Matched A/B pairs | FPS A → B | Change | P99 ms A → B |
|---|---:|---:|---:|---:|
| Kokiri Forest | 2 | 29.44 → 30.72 | +4.3% | 45.03 → 51.14 |
| Hyrule Field | 3 | 27.57 → 29.20 | +5.9% | 59.76 → 55.94 |

All five pairs passed the pressure and draw-count checks. Average FPS increased
in each pair. Forest had slower long frames. Both full B samples in Forest had
fewer draws per frame than A. The small number of pairs limits the comparison.
In Field, C gave 27.64 FPS over 63 seconds, close to A at 27.42. B gave 29.60.
Neither C sample in Forest passed the CPU pressure check.

Both Market A runs exceeded the CPU pressure limit. No A/B pairs passed all
checks there. Including intervals with high CPU pressure gave nine matched
pairs, 22.06 → 25.04 FPS and 35 → 8 frames over 100 ms. Treat this as supporting
evidence only. The [earlier compute tests](#mesh-fallback-compute-pipelines)
used separate controls and passed the pressure checks on the matched intervals.
These tests do not establish cold-cache performance or visual correctness.

### Check of the rebuilt renderer

The ARM64 build ran in a private game folder on the Odin 3. With all six overrides
absent, the log showed `defer_mesh_compute=1`, `wait_at_part_end=1`, 2,297 programs
delayed and `RX_VK_RECORDER_PARTS=0`. The two previous values above restored the
hand-off by part and delayed only 10 programs. This confirms that the source
defaults and the overrides work.

The full Market samples gave 25.15 FPS with automatic selection and 20.97 FPS
with the previous settings. Nine intervals passed the pressure checks with the
new defaults and none with the previous settings. These full samples cannot
establish the size of the gain.

## Turnip vertex multiply experiment

We removed the experimental `RX_VK_TURNIP_MUL16` switch after these tests.
The experimental renderer based on `a0516c675`
replaced the high word of an unsigned multiply by 16 with a right shift.
The renderer logged the rewrite in both enabled Market samples and neither
control. The older launcher warned about the switch because its list lacked it.

We ran the [camera test](#repeat-the-comparison) with the new Odin defaults, frame
tracing and a warm cache. Only `RX_VK_TURNIP_MUL16` changed. The four completed
63-second samples passed the load checks at 1050 MHz. In order, they gave
28.082 FPS off, 27.779 on, 28.270 on and 27.947 off. The mean of the two runs
per setting changed by 0.01 FPS.

| Market, 14 matched pairs | Draws per frame | FPS | GPU ms per frame | P99 ms | Frames over 100 ms out of 1,680 |
|---|---:|---:|---:|---:|---:|
| Off | 1,131.8 | 28.18 | 31.91 | 89.24 | 16 |
| On | 1,133.6 | 28.38 | 31.72 | 91.40 | 12 |

The matched gain was 0.7%. The enabled runs fell on opposite sides of both
controls. The test did not show a consistent improvement.

The first enabled Market attempt stalled under memory and disk pressure.
The table uses the retry. During the enabled Hyrule Field warm-up, Linux ran
out of memory and stopped Longshot and a Steam helper. There was no valid
Field comparison. These tests do not establish the cause of the memory failures.

## Other experiments and next measurement

- `RX_VK_TURNIP_PASS_BATCH=4` saved about 18 pass ends per frame in Market. It used 384 MB of extra
  buffers. With direct recording on both sides, FPS rose from 18.04 to 18.24. Draw counts varied and
  the second pair gained only 0.23%. Leave batching off.
- `RX_VK_TURNIP_CLEAR_DISCARD=1` skips the initial load of fully overwritten depth or stencil aspects.
  The explicit clear remains. Market averaged 16.41 FPS off and 16.49 on. The runs overlapped.
  Leave it off. Neither experiment used the matched camera pan protocol.
- The clear and draw pass tests passed after the removal. The mesh model detected all 13 intentional
  faults. Those checks do not establish visual correctness or performance on the device.

See [Market at 14 FPS](market.md) for the player session, GPU gaps and stationary pass timings.
Start with the main colour and depth passes. Keep the resolution fixed for the next comparison.

[Paired vertex table reads](market.md#result-of-the-paired-read-test) gave 16.58 FPS off and 16.53 FPS on in stationary Market. Keep the experiment off.

[One vertex address comparison per entry](market.md#result-of-the-range-test) gave 16.54 FPS off and 16.30 FPS on in stationary Market. Keep the range switch off.

[Skip searches for empty vertex buffers](market.md#result-of-the-empty-buffer-test) gave 16.59 FPS off and 15.42 FPS on in matched Market intervals. Keep the switch off.

[Vertex table occupancy](market.md#market-occupancy-result) found 27,172 empty tables in two Market samples. Test a shader variant that omits all 16 entries when the bound table is empty.

[Short vertex pipeline](market.md#market-result-for-the-short-vertex-pipeline) raised matched Market performance from 16.04 to 17.75 FPS (+10.6%) at 1536 × 864. Use `RX_VK_TURNIP_VERTEX_SHORT=1` to test it.

[Other areas, table transitions and Market stutters](vertex-transitions.md) covers the four-area test, controlled buffer bindings and two long pipeline builds during a camera turn.
