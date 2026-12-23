# Longshot v4.2.0-149 for ARM Linux

This update brings the [ARM Linux v4.0.0 release](https://github.com/seregasmith/ARM_Linux_Longshot/releases/tag/v4.0.0) up to [upstream v4.2.0](https://git.magicbean.dev/MagicBeanDev/Longshot/releases/tag/v4.2.0) plus [54 later upstream commits](https://git.magicbean.dev/MagicBeanDev/Longshot/commit/8283a504fe51615bffe6a881122428d58ae2cc71). It also improves Steam launch and shader cache recovery on Armada OS.

## Setup

1. Run `Longshot-v4.2.0-149-g6c627e55a-aarch64.AppImage`.
2. Select your `.nup` file and output folder. If you have a compatible ZIP, select it under **Shader dump**. Otherwise, leave the field empty so Setup can prepare shaders on your device.
3. When the build finishes, select **Add to Steam**. On a new ARM64 install, Steam starts `longshot` directly. If you still have an old shortcut, use the new entry in Game Mode.

**Upgrading from v4.0.0?** Keep your existing cache. We verified a full dump restore on Odin 3 with Turnip Mesa 27.0.0-devel and the new renderer. Other driver builds and older dumps can differ. If Setup rejects your ZIP, clear the selection and prepare shaders locally. Use **Dump Shaders** to save a new ZIP for future builds.

## Features

### From upstream Longshot

- Set up game controls, shortcuts and mod controls on one **Bindings** page. Adjust gyro sensitivity and recalibrate your controller from the **Motion** page.
- Pin objectives in the **Progress** panel and open mod pages from the pause menu.
- Choose your output resolution and aspect ratio together. Dynamic resolution now starts at 100%.
- New motion vectors help temporal upscalers track moving grass, character animation and water in Zora’s River.
- **Restart** and **Quit** now offer to save first.

### Changes in the ARM Linux fork

- Fixed ARM64 Linux builds that selected the x86-64 target.
- Setup now remembers the Turnip driver for Steam. It recognizes both older and newer shader preparation records when it selects a driver or exports a dump.
- Setup checks the GPU, driver and renderer before it activates a restored cache. If a check fails, see `diagnostics/logs/shader-dump.log` in the game folder.
- On Adreno 830 with Turnip, the renderer now waits for each part of the command list to finish recording before it continues. It builds selected mesh pipelines on first use. Both changes apply automatically.
- An optional vertex shader skips unnecessary memory searches when all entries in a table are empty. To try it on Odin 3, add `RX_VK_TURNIP_VERTEX_SHORT=1` to `config/longshot_env.txt` and restart the game. Remove the line to return to the default.

## Performance

On **AYN Odin 3**, the optional short vertex shader raised Market performance from **15.97 to 17.77 FPS (+11.3%)**. GPU time fell from 52.69 to 48.02 ms per frame.

| Test | Scene | Control | With change |
|---|---|---:|---:|
| Skip empty table searches | Market | 15.97 FPS | 17.77 FPS |
| Prepare three short vertex pipelines early | Market | 18.20 FPS | 18.50 FPS |
| Move vertex reads closer to first use | Market | 19.29 FPS | 19.59 FPS |
| Move vertex reads closer to first use | Kakariko | 20.59 FPS | 20.75 FPS |

We tested each change separately at 1536 × 864 with dynamic resolution off. The last three rows used a device-specific test profile. The gains do not add up. These tests compare individual settings within development builds. We did not run a direct FPS comparison against v4.0.0 or upstream.

Long views toward the castle in Market and across Kakariko can still drop below 30 FPS. We kept the original vegetation distance.
