# Odin 3 on Armada OS — December 2026 Turnip tests

Last updated 20 December 2026. Target hardware was an AYN Odin 3 running ARM64 Linux with Mesa Turnip
27.0.0-devel. Keep the handheld preset and the fixed **1536 × 864** game picture. Gamescope reported a
1920 × 1080 display. Use the game picture to check the render resolution.

## Start here

**Keep the recorder defaults for general play.** Direct recording and a change to submission scheduling
helped in Market but cost FPS in Kokiri Forest. Moving only command buffer resets and begins to the
render thread gave no consistent gain.

**Repeat the measurements on a new build before changing a default.** The recorder tests used a local
renderer with the experimental Turnip vertex bounds rewrite enabled in both arms. A player later reported
that the game failed with the test renderer and the rewrite enabled. Restoring the previous renderer and
environment file restored play. The rollback changed both files, so it did not isolate the cause.
The results below describe the earlier build. We did not run the final source revision on the handheld.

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

## Other experiments and next measurement

- `RX_VK_TURNIP_PASS_BATCH=4` saved about 18 pass ends per frame in Market. It used 384 MB of extra
  buffers. With direct recording on both sides, FPS rose from 18.04 to 18.24. Draw counts varied and
  the second pair gained only 0.23%. Leave batching off.
- `RX_VK_TURNIP_CLEAR_DISCARD=1` skips the initial load of fully overwritten depth or stencil aspects.
  The explicit clear remains. Market averaged 16.41 FPS off and 16.49 on. The runs overlapped.
  Leave it off. Neither experiment used the matched camera pan protocol.
- The clear and draw pass tests passed after the removal. The mesh model detected all 13 intentional
  faults. Those checks do not establish visual correctness or performance on the device.

Next, [profile](../dev/reference/profiling.md) the stationary Market view on the clean build. Compare
recorder waits, submission timing, readback waits and GPU execution time during slow frames. Check for
GPU idle time before changing submission scheduling. The earlier tests did not establish the cause
of the stalls.
