# Longshot performance on the AYN Odin 3

## Result

In the slow Market scene, the latest baseline reached **9.9 FPS** with all draws enabled and the restored shader cache. The median GPU time was **95.4 ms per frame**, compared with **90.0 ms** in the earlier occlusion test. The minimum goal is **20 FPS**, and the target is **30 FPS**. The latest baseline needs a GPU saving of at least **45 ms per frame** to reach the minimum goal. [Latest baseline][color-store-off] [Earlier baseline][queries-on]

```text
GPU time per frame                     Each block is approximately 5 ms

Slow scene        95.4 ms  ███████████████████
20 FPS budget     50.0 ms  ██████████
30 FPS budget     33.3 ms  ███████
```

## Test setup

- AYN Odin 3, ARM64 Linux, Adreno 830, and Mesa Turnip `27.0.0-devel`. The final runs used Armada with Linux `7.2.6` and Gamescope. [Device log][device]
- The display was **1920 × 1080**. The game used a **1536 × 864** render target in the handheld profile. The tests kept that resolution. A 50% render-resolution test was declined. [Display log][device] [Render-pass profile][pass-profile]
- The comparisons use gameplay from the slow scene after loading. They exclude menu frames, including the early 30 FPS menus, and exclude samples that cross a scene or test-phase change. The later occlusion comparison uses the medians of five settled 120-frame windows per setting.
- Most comparisons use runs made during the investigation. The logs show some changes in scene work between runs. The most direct comparisons change a setting within one run.
- Turnip reported that it could neither import host memory nor run native mesh shaders. Longshot placed the guest memory pools in Vulkan memory and ran mesh work through its compute fallback. [Device and memory log][device]

## Performance tests

| Run | Change | Result in gameplay | Conclusion |
|---|---|---|---|
| `2811_1159` and `2811_1206` | Change `RX_VK_PLACED_LATER_MB` from the 64 MB default to 1 MB | Comparable busy samples showed 9.8 and 10.4 FPS. The largest hitch in the reported 600-frame blocks was 5.78 s and 0.98 s. | The 1 MB setting can defer more allocations until the GPU uses them. These runs show a difference in hitches. A sustained gain remains unverified because the scene work and loading differed. [Default][placed-default] [1 MB][placed-1] |
| `2811_1351` | Alternate indirect mesh conversion modes 2 and 1 | In frames 841–1440, the settled A/B samples gave about 9.80 and 9.69 FPS. The GPU counters through frame 1440 reported 96.99 and 96.70 ms per frame. | The batch path worked. Both modes gave similar sustained performance. [Mesh A/B][mesh-ab] |
| `2811_1638` | Set `TU_DEBUG=sysmem` and use the 1 MB placement setting | 9.9–10.0 FPS and about 95.5–96.1 ms of GPU time per frame in the steady part of the run. | The result was close to earlier runs at about 97 ms per frame. It provided no large gain. [System-memory test][sysmem] |
| `2911_1824` | Omit the draws of 20 selected graphics programs for 30 seconds, then restore them | 9.6 → 10.9 → 9.8–9.9 FPS. GPU time was 96.5 → 83.6 → 95.4–96.3 ms. | The middle phase saved about 13 ms per frame across the whole scene. The render-pass count rose from 157 to 185. The test omitted scene content, so the FPS result describes that test picture. [Draw omission][omit] [Restored draws][restore] |
| `2911_1830` | Increase `RX_VK_PART_MAX` from 512 to 2048 | 8.4–8.7 FPS in steady gameplay, with 96.9–99.7 ms of GPU time. The longest GPU submission rose from about 44 ms in the 512 run to about 82 ms. | The larger parts made the scene slower. Use 512 for this setup. [Split limit][split-limit] [512 baseline][restore] |
| `2911_1850` | Restore the 512 split limit and log the GPU clock | 9.5 FPS and 90.0 ms of GPU time per frame at the median. All 75 clock samples in the five settled windows were at the reported 1050 MHz limit. Linux listed 1100 MHz as the highest available clock. | In an ideal estimate where GPU time falls in direct proportion to clock speed, the extra 50 MHz would save about 4 ms per frame. [Clock limit][clock-limit] [Gameplay samples][queries-on] |
| `2911_1858` | Set `RX_VK_OCC_QUERIES=0` | At the same 1050 MHz clock, median FPS fell from 9.5 to 8.3. Draws rose from 2,831 to 3,181 per frame. GPU time rose from 90.0 to 100.7 ms. | The queries removed enough hidden draws to save 10.7 ms of GPU time per frame in this comparison. Keep the queries on. [Queries on][queries-on] [Queries off][queries-off] |
| `2911_1923` | Set `RX_VK_READ_ONLY_COLOR=0`, then `1` in a second run of the same renderer | Both runs gave a median of 9.9 FPS across five settled 120-frame windows per setting. Median GPU time rose from 95.4 to 96.3 ms. With the test on, the renderer skipped 18.7 color stores and started 1.3 extra passes per frame at the median. | This test showed no speed gain. The runs used the same restored shader cache. Median draw counts were 2,973 and 2,989 per frame. [Stores on][color-store-off] [Test on][color-store-on] |

## Where the GPU spends time

The pass profile measured **82.12 ms in graphics passes out of 96.65 ms of total GPU time**. The largest entries in that profile were main-scene color and depth passes. Indirect mesh argument conversion used only **0.08 ms per frame**. [Pass profile][pass-profile]

```text
GPU profile by work type              Each block is approximately 5%

Graphics passes       85.0%  █████████████████    82.12 ms
Compute dispatches     9.7%  ██                   9.35 ms
Mesh fallback          3.9%  █                    3.82 ms
Other GPU work         1.4%                       1.37 ms
```

- The more detailed profile put **29.10 ms** in runs of the five highest-ranked graphics programs and **58.38 ms** in the top 20. Its extra timestamps wait for GPU work and change overlap. The draw-omission test measures the net result when those draws are absent. [Program profile][program-profile] [Draw omission][omit]
- In one draw-statistics frame, the top 20 accounted for **31% of the recorded vertex shader invocations** and **0.6% of the recorded fragment shader invocations**. One program ranked second in the detailed profile and recorded zero fragment shader invocations in that frame. This supports an investigation of vertex processing, depth work, and their memory reads. It gives one sample of work counts. [Draw statistics][draw-stats]
- A check of older local shader metadata found that the vertex stages of **19 of the top 20 programs** use global memory. Their draw runs totaled about **56 ms** in the detailed profile. That time includes the complete draw runs. The cost of global-memory loads alone remains unknown.
- In a settled run, renderer replay took **15.78 ms per frame**, including **0.77 ms** for memory synchronization. GPU time was **96.4 ms** in the same window. The CPU and GPU can work at the same time. These durations do not add directly. [Replay and GPU timing][coverage-first]

### Render-pass breaks

The baseline in `2911_1923` recorded about **154 guest barriers per frame** with flags `0x11` or `0x12`. That count includes barriers issued outside a render pass. In the older `2211_0745` pass trace, 514 breaks with these flags had a following trace entry. The next entry had different target details in 482 cases, and showed a dispatch or other work in 32 cases. The same trace showed 192 mesh fallback breaks followed by a pass with the same recorded main-scene target details. These are trace entry counts. [Current barrier counts][guest-barrier-counts] [Earlier pass trace][pass-break-trace]

`RX_VK_PASS_BREAK_LOG=1` measures the current build in the regular file log. It checks all attachment views, the render area, and the command buffer. It counts breaks with the same targets and intervening GPU work, breaks with the same targets without other work, breaks that change targets, and breaks that reach the end of a recording. The count can identify places to check for dependencies before a merge. It does not change the pass order or the shader cache.

Run `2911_1948` used the restored cache and gave **9.9 FPS**, **95.9 ms of GPU time**, and **158 passes per frame** at the median. The comparison uses the four settled 120-frame windows that end at presents 2040 through 2400. It excludes loading and menu frames. [Gameplay log][pass-break-run]

| Pass end | Same targets without other work | Same targets with other work | Different targets | Recording ends |
|---|---:|---:|---:|---:|
| Guest barrier `0x11` | 0.0 | 0.9 | 1.0 | 0.1 |
| Guest barrier `0x12` | 0.0 | 0.0 | 68.1 | 0.7 |
| Mesh fallback compute | 0.0 | 27.9 | 0.0 | 0.0 |

The table shows medians of breaks per frame. Of the mesh breaks, **20.6 per frame** followed a pass with a single fallback draw and no clear. A batching test can start with two such draws on the same targets. Each draw needs its own geometry output while both sets of records are in use. The compute work must use only data that is ready before the first draw. Keep the original draw and occlusion query order. The count gives the number of occasions to check these conditions. [Gameplay log][pass-break-run]

## Shader cache and diagnostic results

| Run or change | Result |
|---|---|
| Early reports through `2811_1142` | The user reported that `HOS_PROFILE=1` caused a crash. Later runs captured frame traces with the profiler off. Some early runs produced frame traces without a usable text log, which limited comparisons of their settings. The cause of the profiler crash remains unknown. |
| File logging, commit `cc6d5e660` | `HOS_FILE_LOG=1` restored `logs/longshot_log.txt` for the normal launch. Run `2811_1159` confirmed that file logging worked. [File-log run][placed-default] |
| Mesh conversion, `2811_1237` and `2811_1257` | Modes 1 and 2 caused shader cache stamp mismatches in the first explicit launch tests. The first A/B used `RX_MESH_CONV` and the log confirmed that the program never read it. The corrected `RX_VK_MESH_CONV` test switched both sides in `2811_1351`. Commits `1760ec7fb` and `cdfdac89d` enabled the Turnip batch path and took this replay setting out of the shader stamp. [Stamp mismatch][mesh-stamp] [Invalid A/B][mesh-invalid] [Corrected A/B][mesh-ab] |
| Draw statistics, `2811_1624` | An early menu capture and gameplay frame 1504 were saved. The program comparison uses frame 1504. [Gameplay capture summary][draw-stats] |
| GPU page-table comparison, `2811_1711`, `2811_1718`, and `2811_1729` | `RX_VK_GP_TABLE=2` with `RX_VK_GP_TEST=1` changes the shaders. The original dump failed the cache stamp check. Runs with a separate cache reported zero differences in the work they checked. They ended before they produced a settled gameplay comparison. On Turnip, `RX_VK_GP_TABLE=2` alone left the GPU check inactive. The run with both variables unset loaded the old dump. [Launch failure][gp-reject] [Separate-cache check][gp-cold] [Check inactive][gp-inactive] [Cache restored][gp-normal] |
| CPU page-table check, `2811_1750` | `RX_VK_PAGE_TABLE_COVER=1` kept the original shader cache. It logged **788,437 matching bindings**, **254 different mappings**, and **two bindings before table initialization**. [First coverage count][coverage-close] |
| CPU page-table check with program IDs, `2811_1807` | It logged **1,064,818 matching bindings** and **360 different mappings**. All 360 came from compute program `26fe0c70` using a virtual buffer. The 20 selected graphics programs had no reported mapping differences. This check compares buffer mappings on the CPU. A separate test would be necessary to validate shader load results or measure a faster load path. [Program coverage][coverage-programs] |
| Automatic draw comparison and clock log | `RX_VK_DRAW_COMPARE` ran the draw-omission test from `longshot_env.txt` with the usual launcher. `RX_VK_GPU_CLOCK_LOG=1` added readings to the same log. Both kept the restored shader cache and worked on the Odin. [Draw comparison][omit] [Clock log][queries-on] |

## Settings and next engineering work

Use the restored cache and the normal handheld settings. Use `RX_VK_PART_MAX=512` or leave it at its default. Remove `RX_VK_OCC_QUERIES=0` to restore occlusion queries. Leave the draw test, `RX_VK_READ_ONLY_COLOR`, and both GPU page-table flags unset for normal play. `HOS_FILE_LOG=1` is available when a run needs a text log.

The next test should measure the cost of global-memory loads in a high-cost vertex shader. Compare an optimized variant with the original shader and check that they give the same results. Build only the modified shader variants and use the restored cache for the other shaders.

The links below resolve to local files in the build directory. Run IDs identify the log folders. The raw logs, frame traces, and shader caches stay with the local runs.

[device]: ../build-linux/install-aarch64/2911_1850/longshot_log.txt#L67
[placed-default]: ../build-linux/install-aarch64/archive/2811_1159/longshot_log.txt#L1872
[placed-1]: ../build-linux/install-aarch64/archive/2811_1206/longshot_log.txt#L2615
[mesh-stamp]: ../build-linux/install-aarch64/archive/2811_1237/longshot_log.2.txt#L110
[mesh-invalid]: ../build-linux/install-aarch64/archive/2811_1257/longshot_log.txt#L2831
[mesh-ab]: ../build-linux/install-aarch64/archive/2811_1351/longshot_log.txt#L2551
[pass-profile]: ../build-linux/install-aarch64/archive/2811_1358/longshot_log.txt#L2254
[program-profile]: ../build-linux/install-aarch64/archive/2811_1402/longshot_log.txt#L2336
[draw-stats]: ../build-linux/install-aarch64/archive/2811_1624/draw_stats_1504.txt
[sysmem]: ../build-linux/install-aarch64/archive/2811_1638/longshot_log.txt#L2201
[gp-reject]: ../build-linux/install-aarch64/archive/2811_1711/longshot_log.txt#L114
[gp-cold]: ../build-linux/install-aarch64/archive/2811_1718/longshot_log.1.txt#L2124
[gp-inactive]: ../build-linux/install-aarch64/archive/2811_1729/longshot_log.1.txt#L104
[gp-normal]: ../build-linux/install-aarch64/archive/2811_1729/longshot_log.2.txt#L109
[coverage-first]: ../build-linux/install-aarch64/archive/2811_1750/longshot_log.txt#L1995
[coverage-close]: ../build-linux/install-aarch64/archive/2811_1750/longshot_log.txt#L2114
[coverage-programs]: ../build-linux/install-aarch64/archive/2811_1807/longshot_log.txt#L2063
[omit]: ../build-linux/install-aarch64/2911_1824/longshot_log.txt#L2231
[restore]: ../build-linux/install-aarch64/2911_1824/longshot_log.txt#L2392
[split-limit]: ../build-linux/install-aarch64/2911_1830/longshot_log.txt#L1934
[clock-limit]: ../build-linux/install-aarch64/2911_1850/longshot_log.txt#L66
[queries-on]: ../build-linux/install-aarch64/2911_1850/longshot_log.txt#L2370
[queries-off]: ../build-linux/install-aarch64/2911_1858/longshot_log.txt#L2315
[color-store-off]: ../build-linux/install-aarch64/2911_1923/longshot_log.1.txt#L1916
[color-store-on]: ../build-linux/install-aarch64/2911_1923/longshot_log.txt#L1801
[guest-barrier-counts]: ../build-linux/install-aarch64/2911_1923/longshot_log.1.txt#L2063
[pass-break-trace]: ../build-linux/install-aarch64/archive/2211_0745/longshot_log.txt#L1677
[pass-break-run]: ../build-linux/install-aarch64/2911_1948/longshot_log.txt#L2008
