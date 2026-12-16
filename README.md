# MaliDS experiment report

[Driver source and build instructions](https://github.com/artmanul7/MaliDS/tree/malids) · RG Rotate · 14–16 December 2026

**Use 0.0.2 m07 as the next baseline.** The most convincing results were a shorter cold start in Kirby and less CPU work in its normal-speed scene. The largest apparent shader speedups came from stress tests. Steady-state FPS changed much less.

| Decision | Changes | Evidence |
| --- | --- | --- |
| Kept | Six compiler changes, NEON index scans, two-level tiler, extra vertex constants | Cold-cache and CPU improvements. Evidence for the vertex change alone is weak. |
| Open | Full texture AFBC on PSP, constant-block reuse, removing redundant depth exports, smaller command blocks on 1 GiB | Small or mixed gains, insufficient independent tests or missing target hardware. |
| Dropped from this build | Zenith compiler set, fixed command-cache cap, five pixel changes as a bundle, four compiler experiments, IDVS package | No reliable benefit on these scenes, low coverage, CPU or memory cost, or regression. |
| Tools only | Allocation tracing, CPU17, GPU18, NIR replay and RGB hashes | Used for selection and validation. No game-specific tuning in m07. |

[Method](#method) · [Early experiments](#early-experiments) · [Compiler](#compiler) · [Pixel work and AFBC](#pixel-work-and-afbc) · [PC replay](#pc-replay) · [Driver counters](#driver-counters) · [Selecting m07](#selecting-m07) · [Why IDVS lost](#why-idvs-lost) · [Open work](#open-work)

## Method

All hardware results below are ours on **Anbernic RG Rotate, T618, Mali-G52, Android 12, ARM64**. Source links explain where ideas came from. Other authors' performance figures are excluded. Results do not establish behavior on RG DS (3 GB), RG DS Plus (1 GB), BananaOS, or other Mali architectures.

| Label | Meaning |
| --- | --- |
| Stock | [MaliSX2 0.7.1](https://github.com/bmdhacks/malisx2/tree/11f03ca291aa19fe2c26e88abe80a50e3ba20859) and unmodified [Mesa](https://github.com/bmdhacks/armsx2-turnip/tree/2b7d7b56958ec5d5eecf30ca49df443085645fd1). Existing [overlap](https://github.com/bmdhacks/malisx2/pull/24), [scheduling](https://github.com/bmdhacks/malisx2/pull/45), [shader/index work](https://github.com/bmdhacks/malisx2/pull/46) and eligible attachment compression are inherited. |
| 0.0.1 | Stock plus six Gamma-derived changes, compiler mask 63. |
| m00 | All four new 0.0.2 switches off, compiler mask still 63. Same-tree control, distinct from stock. |
| m15 | All four switches on. A useful test build, superseded by m07. |
| m07 | Decimal 7, NEON + two-level tiler + vertex FAU. Selected. |
| 0.0.3 | Rejected IDVS experiment based on m07. |

Early prototypes reused the version numbers 0.0.1 and 0.0.2. The Zenith and low-memory prototypes are identified by name below. Neither is in the selected code. Experiment numbers in different series are local to each series.

- **Dreamcast** used EasyCast 0.3.2.5 test builds. Dead or Alive 2, the Shenmue intro in Per Pixel mode, Sonic Adventure 2, Crazy Taxi and Sega Rally 2 (Windows CE). The longer intro matters because a short trace misses later changes.
- **PSP** used EasyPSP benchmark builds with saved scenes in God of War and Gran Turismo. The later uncapped runs render offscreen with frame skipping off. Their throughput exceeds display refresh.
- **3DS** used Azahar RF Stream and its benchmark build. Kirby: Planet Robobot runs automatically from a saved 2× scene with effects and explosions. VBlank/s measures emulation progress. Normal speed is about 60 VBlank/s.
- CPU is process usage relative to one core. 120% is 1.2 cores. Compare CPU time per frame when throughput differs. GPU intervals include dependencies and synchronization. Process RSS, Android GPU accounting and allocations tracked inside Vulkan can overlap. Never add those totals.
- Correctness runs compare programmatic RGB hashes aligned by emulated frame. Speed runs avoid readback. Equal hashes cover sampled frames only. They cannot establish accuracy elsewhere or verify audio. No game data, saves, shader dumps or private device traces are included.

## Early experiments

**[Zenith patches 009–012](https://github.com/zenmode-adri/Zenith/tree/c8f9cd83d426ecceffcd4033e863d882e74f09a8/projects/ROCKNIX/packages/graphics/mesa/patches/RK3326) — dropped.** Four compiler patches were adapted to the pinned Mesa tree. Uncapped DOA2 went from 135.53 to 135.96 FPS and Shenmue from 136.88 to 134.51. In Shenmue 2× two of 601 hashes differed. The manual check found no obvious artifact. The cause remained unresolved and the speed result did not justify the change.

**[Free command blocks](https://github.com/TheGammaSqueeze/malisx2/commit/8fd88755631a803d941667254c9abe80aa456f20) — dropped for now.** The original limit was 512 blocks including up to 32 large ones. The low-memory variant kept 96 including up to 8 large ones below 1,536 MiB total RAM. The theoretical free-pool ceiling fell from 62 to 13.5 MiB. A forced stress test freed 24.04 MiB. Forcing the limits in actual game comparisons freed zero blocks. GPU peaks stayed at 104.76 MiB in DOA2 2× and 415.50 MiB in Shenmue 2×. Revisit only if the free pool grows under real pressure.

**Where did the 415 MiB go?** In one live Shenmue 2× run per backend, Android reported GPU peaks of 256.10 MiB for system GLES, 384.26 for system Arm Vulkan and 415.50 for MaliSX2. Different backends make different allocation decisions. A separate instrumented MaliSX2 run gave this snapshot.

| Tracked category | MiB |
| --- | ---: |
| App allocations with active bindings, counting overlapping ranges once | 179.27 |
| Remaining space inside app blocks, including alignment and reserve | 173.00 |
| Tiler backing | 32.00 |
| Commands, including active work | 7.50 |
| Descriptors | 4.89 |
| Shader code, TLS and other internal areas | 1.64 |
| Tracked total before rounding individual rows | 398.31 |

The largest lead was one 128 MiB transparency buffer inside a 256 MiB app-side VMA block. The other half had no recorded binding in that run. It cannot safely be reclaimed by shrinking a driver command cache. Android and the allocation logger sampled at different times. Their difference does not identify a particular missing allocation. Application changes were outside this fork.

## Compiler

**Kept as 0.0.1.** We adapted [the stage cache](https://github.com/TheGammaSqueeze/malisx2/commit/6065070e80174194fceb79701705384aaf15ac8d) and [the Bifrost compiler patches](https://github.com/TheGammaSqueeze/malisx2/commit/55dd58abd6123ca563bb302a2c8e99f216da886b) from TheGammaSqueeze. The isolated suite used 306 measurements across 42 processes, three shuffled series, fresh Vulkan pipeline caches and elapsed time including worker waits. S2 and S16 are synthetic vertex shaders with different live vector counts, loops and branches.

| Change tested separately | Median pipeline creation, ms | Interpretation |
| --- | ---: | --- |
| Coalesce concurrent stage requests | 32.12 → 21.85 | Four threads requesting the same pipeline compiled its vertex stage once instead of four times. |
| Share fragment stages across compatible vertex interfaces | 65.76 → 59.67 | Twelve pipelines with varying vertex constants. The key still accounts for layout, varyings, clipping and fragment state. |
| Cap the first three optimizer loops at 2/1/1 | 9.84 → 7.59 | S2 improved. No S16 win. Fewer rounds may leave more work in generated code. |
| Skip a reduced-register attempt when peak demand is too high | 638.91 → 628.94 | S16 went from 91 to 90 attempts. Ranges overlapped. |
| Copy eligible memory-resident phi values directly | 638.91 → 181.72 | S16 needed 21 attempts. Code shrank from 32,560 to 26,784 bytes. |
| Spill several failed allocations per retry | 638.91 → 120.16 | S16 needed 12 attempts. Code grew to 35,536 bytes and TLS from 1,260 to 1,308 bytes. |

These isolated improvements overlap. Adding them would substantially overstate the gain.

**Stock versus the complete 0.0.1 package.** In Kirby with three runs per driver, empty caches, Vulkan, hardware shaders, VSync on and asynchronous compilation off, median first display fell from **956 to 842 ms**. Cumulative waits of at least 4 ms fell from **1,227 to 1,059 ms**. A late pause around 100 ms remained. Neither Dreamcast nor PSP showed a consistent steady-state FPS gain.

| PSP scene, median of three | Stock FPS | 0.0.1 FPS | Stock CPU % | 0.0.1 CPU % |
| --- | ---: | ---: | ---: | ---: |
| God of War 2× | 49.73 | 49.73 | 83.3 | 78.9 |
| God of War 3× | 26.75 | 26.76 | 51.9 | 49.1 |
| Gran Turismo 2× | 60.27 | 60.19 | 82.7 | 76.3 |
| Gran Turismo 3× | 60.33 | 60.32 | 83.7 | 77.7 |

In-game RSS was 4–10 MiB lower, but the peak was reached before timing in 23 of 24 runs. Peak RSS fell by 9.4 MiB in God of War 3× and rose roughly 2–5 MiB elsewhere. Gran Turismo was capped here.

## Pixel work and AFBC

### Five shader and constant changes — dropped as a bundle

In DOA2 and Shenmue at 2×, fragment passes occupied nearly 89% of the measured GPU intervals. That includes tile operations, memory and dependencies. It motivated these experiments but did not prove an arithmetic bottleneck.

1. Repeat common-expression elimination and combine adjacent aligned UBO loads, following [PR 46](https://github.com/bmdhacks/malisx2/pull/46).
2. Prioritize FAU constants by uses per word and loop nesting. One synthetic fragment shader went from 64 remaining static loads to 48. Real coverage was poor.
3. Turn eligible 9–16 element private fragment arrays into SSA selects to avoid local-memory traffic.
4. Remove a redundant write of the original fragment depth when safe. Three exports disappeared in God of War. The independent speed effect is unknown.
5. Try [CPU-side uniform copies](https://github.com/TheGammaSqueeze/malisx2/commit/fd245a8dc379dd27ebe6091931a80c2a94ec015d). A buffer can change between recording and submission. A one-time command buffer alone cannot establish that the copied values will stay valid.

God of War 2× went from 49.34 to 50.47 FPS, but CPU rose from 78.35% to 83.36%. At 3× it went from 26.64 to 26.97 FPS and 48.93% to 51.30% CPU. Gran Turismo stayed near 60 FPS. Across the five Dreamcast games the change ranged from −1.11% to +0.19%. Kirby reached 300 VBlanks in 6,083 versus 6,094 ms. Two frequency-limited runs were excluded. The first four switches passed 143,360 synthetic color/depth comparisons. That check did not exercise the CPU copy. No global enablement.

### Texture AFBC — open for PSP

We measured eligible bindings before changing allocation. God of War reached 58.4–58.5% and Gran Turismo 31.5%. Adding RGB565 covered an additional 23.64% in the long Shenmue scene and 10.28% in Rally. Combined coverage was 0.13–2.83% in DOA2, Sonic and Taxi, zero in Kirby. Binding frequency does not measure bytes transferred.

Based on mamaich's [texture rules](https://github.com/mamaich/malisx2-rg52mini/commit/b511c07be8943eb60b5491e59e0e5f6077270d0a), [format work](https://github.com/mamaich/malisx2-rg52mini/commit/7e4a41d522658c3a2c6bca53f276a0e0fb50ade1) and [follow-up](https://github.com/mamaich/malisx2-rg52mini/commit/af9083fe255db9163038189f94f71bef5b8d48cc). Both modes restricted compression to eligible optimal 2D RGBA8, R8 and RGB565 textures with one level, layer and sample, usage mask 6 or 7, no external memory or extra flags. Selective mode imposed 128-pixel alignment. Full mode removed that restriction.

| Scene | Selective vs control | Full vs control |
| --- | ---: | ---: |
| God of War 2× | +1.44% | +2.02% |
| God of War 3× | +0.42% | +0.63% |
| Shenmue 1× | +0.11% | +0.28% |
| Sega Rally 2 1× | −3.63% | −0.02% |
| Gran Turismo 2× capped | — | 60.195 → 60.183 FPS |
| Gran Turismo 3× capped | — | 60.306 → 60.310 FPS |
| Gran Turismo 2× uncapped | — | 126.334 → 127.570 FPS |
| Gran Turismo 3× uncapped | — | 68.926 → 69.323 FPS |

All 65,536 RGB565 values passed a color check. The two Dreamcast scenes also passed visual review. Compression can cost memory. A 64×64 RGB565 allocation grew from 8 to 36 KiB in full mode, RGBA8 from 16 to 68 KiB. No consistent RAM saving. Full AFBC warrants repeats on a bandwidth-limited PSP scene. Selective AFBC and mipmapped extensions stayed out.

## PC replay

We adapted [mamaich's nirc](https://github.com/mamaich/malisx2-rg52mini/tree/ea6960d495f5bef88f42c8142e6cf3bfc8d38e3f/tools/nirc) for offline replay. Baseline output matched all **502** captured compilations from eight scenes. This verifies the compiler comparison, without predicting frame time or hardware correctness.

| Experiment | What changed | Decision |
| --- | --- | --- |
| [Recompute cheap vertex expressions](https://github.com/mamaich/armsx2-turnip-rg52mini/commit/80ebe96652baa66d7b3df42f6833d36d42add9b3) | 43 vertex binaries changed. Some used fewer registers but many had more instructions. | No lower modeled cost. |
| [Simplify nested conditions](https://github.com/mamaich/armsx2-turnip-rg52mini/commit/ca7ec00ef846965ed6104e1eece90030ad08e4a9) | One Shenmue fragment program went from 664 to 661 instructions. Memory cost remained 45. | No benefit on the limiting path. |
| [Lower register threshold from 5,000 to 4,500](https://github.com/mamaich/armsx2-turnip-rg52mini/commit/cb561d6f8142085e4e02a909e22b96c4e4e87cdf) | No relevant shader crossed the threshold. | Wait for a matching workload. |
| [Loop counter comparisons](https://github.com/mamaich/armsx2-turnip-rg52mini/commit/09f440f28ca314134815f5ac24e00bd48b2de685) | No change on the captured set. | Revisit with another loop-heavy workload. |

Changes by scene were Kirby 33/220, God of War 6/56, Gran Turismo 4/43, Shenmue 1/58, DOA2 0/29, Sonic 0/29, Taxi 0/38 and Rally 0/29. Of 44 changes, 42 increased instruction count. None lowered estimated cycles, memory cost, TLS or spilling.

**Later TLS check (idea 11).** We checked [redundant local loads](https://github.com/mamaich/armsx2-turnip-rg52mini/commit/a2801dfba587e2aace170b953891735c50af340a) separately. Only one Shenmue program used TLS, 128 bytes both before and after register allocation. The seven reads used distinct dynamic address expressions. Runtime aliasing remains possible. No demonstrated duplicate to remove. A spill fix would target a different problem. This idea did not enter the hardware package.

## Driver counters

[Peel](https://github.com/ievy3/Peel-3DS) suggested revisiting geometry ranges, descriptor reuse and command allocation. The diagnosis covered all eight scenes. An earlier index scan near 1 ms/frame in DOA2 and Shenmue 2× motivated checking reuse before implementing it. The numbered entries below belong to the later driver shortlist.

| ID | Idea and source | Observation and decision |
| --- | --- | --- |
| 1–2 | [Reuse compatible texture tables](https://github.com/mamaich/malisx2-rg52mini/commit/4227fa67fbf1b33ac4825d274bddc7906eba0dd6) and [ignore unused sets](https://github.com/mamaich/malisx2-rg52mini/commit/8926118f810826cc05cb8ddcbe7f9f9f6852d199) | 198 + 84 candidates in 2,660,454 copies. Too few. |
| 3 | [Reuse FAU blocks](https://github.com/mamaich/malisx2-rg52mini/commit/fa1831a82cfac3d401519a2e775d494f209f3714) | 466,534 of 1,226,860 Kirby blocks matched with UBO copies. Matching addresses cannot guarantee matching contents. Tested a limited path without UBO copies. Disabled by default. |
| 4 | [Update only affected stages](https://github.com/mamaich/malisx2-rg52mini/commit/389684692a290dc17a9f6841bbfbebbea177daba) | 25,487 matches represented about 6.45 ms total over eight scenes and overlapped idea 3. Defer. |
| 5 | Extend the [last-range cache](https://github.com/bmdhacks/malisx2/commit/628f1d4eb9788ebce0023364eb27aeeabb86a860) | Simulated LRU sizes 4 and 8 with invalidation. Zero extra hits in 2,428,238 scans. Cross-frame reuse without write tracking was excluded. |
| 6 | [Index min/max](https://github.com/bmdhacks/malisx2/commit/c6ade4e7b677b12327cc5a6683fe0ad539d08022) | Kirby spent 7.557 s of 61.971 s in U8 scans. Repeat 7.21/59.75 s. 536,051 U8 calls accounted for 91.3% of its scan time. Added NEON including shorter U16/U32 paths. |
| 8 | [Tiler hierarchy](https://github.com/mamaich/malisx2-rg52mini/blob/ea6960d495f5bef88f42c8142e6cf3bfc8d38e3f/docs/changes.md#L1480-L1526) | 23,768 context packs, two active levels in all eight scenes. Changed 0x82 to 0x0a only on the two-level v7 path. |
| 9 | [Indexed vertex shading](https://github.com/mamaich/malisx2-rg52mini/commit/98a8fdf47fdbfa159fe253862f2998f2565c4911) | 2,629,024 direct draws passed an initial filter. It could not tell us how many vertices would be culled. Tested later. |
| 10 | [GPU index ranges](https://github.com/mamaich/malisx2-rg52mini/commit/f56aa78c04c5f6884185d8699e07a89cf8ccc332) | 2,404,164 of 2,420,608 scans eligible. Overlaps work saved by NEON. Tested later. |
| 12 | [Command block sizing](https://github.com/bmdhacks/malisx2/commit/000ba2f3e0f7354db59be25b7ce960129ae2d968) | 209 new blocks for 199,640 requests. Allocation and return took at most 0.228% of the window. Low speed priority. Model smaller blocks for RAM separately. |
| 13 | [More FAU words](https://github.com/mamaich/malisx2-rg52mini/commit/1728a5bc2f1495a399717a8c147de50ba23f402c) | Static model found 468 of 650 remaining eligible loads across 40 of 59 vertex shaders. None added for 179 fragment shaders. Implemented the general vertex path using spare capacity up to 64 words. |
| 17 | [Diagnostic counters](https://github.com/mamaich/malisx2-rg52mini/commit/896df12747caafcea29850bec8a7f8a5c9f34247) | Instrumentation in separate builds. Counts describe opportunity, not realized gains. |

## Selecting m07

The first m15 versus m00 Dreamcast series gave +0.48% in DOA2, +2.03% in Shenmue, +2.46% in Sonic, +3.77% in Taxi and −1.00% in Rally. Rally's loss did not reproduce. These numbers belong to **m15**. The second series below isolates each switch by removing it from the full package.

| Mask | Removed from m15 | Interpretation |
| --- | --- | --- |
| m14 | NEON (bit 1) | Kirby at game speed went from 129.58% CPU without NEON to 119.62% with it. Strongest CPU lead. |
| m13 | Tiler (bit 2) | Gran Turismo 127.08 → 129.09 FPS, Taxi 185.92 → 195.42. Taxi's +5.1% is a single conditional result. |
| m11 | Vertex FAU (bit 4) | Kirby 82.24 → 83.03 VBlank/s. Under 0.1% change in PSP. Provisional. No qualifying dynamic UBO path in Dreamcast. |
| **m07** | Constant reuse (bit 8) | Removing it helped three Dreamcast games by 0.44–1.17%, cost 1.62% in Taxi and was flat in Rally. Leave off pending repetition. |

**Selected m07 versus m00.** Gran Turismo 2× uncapped gained 1.12%, God of War 2× about 0.07%. Kirby 2× at game speed used **131.66% → 120.34% CPU**, 11.32 percentage points or **8.60% less**. Peak process memory rose 2.61 MiB. Uncapped Kirby gained 2.44%. The often-quoted 9.14% CPU reduction and 11.25 MiB increase belong to m15. The m07 observations are single runs. Percentages use unrounded inputs when available.

### Measurement windows

- PSP ran 2× at 960×544 offscreen for 14 seconds per timing window. Separate checks matched 3,600 RGB and VBlank samples across six variants and two games. God of War GPU events cover only part of the window because the event buffer filled.
- Kirby normal speed used fresh caches and the last 30 seconds for CPU. All 1,920 samples per screen per variant matched the stock reference. Uncapped tests compared VBlanks 300–1,500 with matching draw counts. No separate uncapped RGB baseline. The big-core ceiling was 2,002 MHz through this window. Later throttling makes longer runs harder to compare.
- Dreamcast ran 1× uncapped. For m07, m13 and m14, 9,012 of 9,015 samples could be aligned and all matched. Three edge frames were outside the reference. Separate 600-frame speed runs had gaps in DOA2 m15 (1), DOA2 m13 (3), Shenmue m14 (2) and Sonic m13 (1).
- Tables show means where repeated and single values elsewhere. A dash means no measurement in this series. Effects depend on other enabled switches. Do not add them. Peak memory is process VmHWM on PSP and Kirby and maximum sampled RSS on Dreamcast. Uncapped Kirby memory includes different end points beyond the common timing window.

### Throughput in FPS or Kirby VBlank/s

| Scene | m00 | m15 | m14 | m13 | m11 | **m07** |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Gran Turismo | 127.17 | 129.09 | 128.72 | 127.08 | 128.99 | 128.59 |
| God of War | 50.24 | 50.48 | 50.16 | 50.05 | 50.47 | 50.27 |
| Kirby normal | 60.04 | 60.02 | 60.05 | 59.97 | 60.01 | 60.10 |
| Kirby uncapped | 81.19 | 83.03 | 82.08 | 83.14 | 82.24 | 83.17 |
| DOA2 | — | 133.34 | 133.80 | 134.13 | — | 134.90 |
| Shenmue | — | 137.79 | 137.99 | 136.51 | — | 138.39 |
| Sonic Adventure 2 | — | 181.59 | 178.93 | 180.41 | — | 182.98 |
| Crazy Taxi | — | 195.42 | 190.82 | 185.92 | — | 192.25 |
| Sega Rally 2 | — | 110.86 | 110.72 | 110.67 | — | 110.86 |

### Process CPU as a percentage of one core

| Scene | m00 | m15 | m14 | m13 | m11 | **m07** |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Gran Turismo | 123.13 | 124.77 | 125.25 | 122.52 | 124.87 | 122.87 |
| God of War | 74.27 | 74.62 | 74.55 | 74.92 | 74.60 | 75.31 |
| Kirby normal | 131.66 | 119.62 | 129.58 | 120.22 | 120.07 | 120.34 |
| Kirby uncapped | 146.20 | 148.13 | 148.35 | 148.27 | 146.11 | 147.63 |
| DOA2 | — | 193.69 | 194.65 | 193.65 | — | 192.69 |
| Shenmue | — | 125.95 | 129.93 | 126.96 | — | 127.28 |
| Sonic Adventure 2 | — | 193.17 | 196.05 | 192.50 | — | 192.39 |
| Crazy Taxi | — | 195.90 | 197.00 | 193.08 | — | 194.09 |
| Sega Rally 2 | — | 150.19 | 150.17 | 150.19 | — | 149.98 |

### CPU ms per frame or VBlank

| Scene | m00 | m15 | m14 | m13 | m11 | **m07** |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Gran Turismo | 9.68 | 9.67 | 9.73 | 9.64 | 9.68 | 9.56 |
| God of War | 14.79 | 14.78 | 14.86 | 14.97 | 14.78 | 14.98 |
| Kirby normal | 21.93 | 19.93 | 21.58 | 20.05 | 20.01 | 20.02 |
| Kirby uncapped | 18.01 | 17.84 | 18.07 | 17.83 | 17.77 | 17.75 |
| DOA2 | — | 14.53 | 14.55 | 14.44 | — | 14.28 |
| Shenmue | — | 9.14 | 9.42 | 9.30 | — | 9.20 |
| Sonic Adventure 2 | — | 10.64 | 10.96 | 10.67 | — | 10.51 |
| Crazy Taxi | — | 10.03 | 10.32 | 10.39 | — | 10.10 |
| Sega Rally 2 | — | 13.55 | 13.56 | 13.57 | — | 13.53 |

### GPU ms per frame or VBlank

| Scene | m00 | m15 | m14 | m13 | m11 | **m07** |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Gran Turismo | 7.82 | 7.70 | 7.73 | 7.83 | 7.71 | 7.73 |
| God of War | 19.19 | 19.06 | 19.22 | 19.26 | 19.09 | 19.15 |
| Kirby normal | 13.57 | 13.34 | 13.33 | 13.42 | 13.52 | 13.30 |
| Kirby uncapped | 12.13 | 11.87 | 12.01 | 11.85 | 11.99 | 11.86 |
| DOA2 | — | 7.86 | 7.88 | 7.95 | — | 7.96 |
| Shenmue | — | 7.15 | 7.16 | 7.22 | — | 7.14 |
| Sonic Adventure 2 | — | 6.00 | 5.94 | 6.18 | — | 5.95 |
| Crazy Taxi | — | 5.56 | 5.50 | 5.92 | — | 5.66 |
| Sega Rally 2 | — | 3.33 | 3.33 | 3.36 | — | 3.34 |

### Peak process memory in MiB

| Scene | m00 | m15 | m14 | m13 | m11 | **m07** |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Gran Turismo | 472.25 | 473.80 | 474.30 | 471.70 | 475.90 | 471.70 |
| God of War | 587.30 | 590.60 | 579.90 | 589.60 | 586.90 | 588.60 |
| Kirby normal | 1532.02 | 1543.27 | 1536.20 | 1538.19 | 1537.94 | 1534.63 |
| Kirby uncapped | 1499.52 | 1538.72 | 1540.59 | 1542.56 | 1534.81 | 1542.74 |
| DOA2 | — | 447.60 | 446.90 | 449.40 | — | 447.00 |
| Shenmue | — | 664.90 | 664.60 | 664.20 | — | 672.10 |
| Sonic Adventure 2 | — | 430.60 | 434.00 | 433.70 | — | 435.70 |
| Crazy Taxi | — | 431.60 | 436.40 | 429.60 | — | 431.90 |
| Sega Rally 2 | — | 419.60 | 421.00 | 419.80 | — | 421.30 |

## Why IDVS lost

**0.0.3 was a test package. Keep m07.** It combined [IDVS](https://github.com/mamaich/malisx2-rg52mini/commit/98a8fdf47fdbfa159fe253862f2998f2565c4911), [GPU index ranges](https://github.com/mamaich/malisx2-rg52mini/commit/f56aa78c04c5f6884185d8699e07a89cf8ccc332) and [16-byte reads](https://github.com/mamaich/malisx2-rg52mini/commit/ca3352b8051628e0b552019e5ee1364bbd1476fd) for eligible aligned U16/U32 ranges. Logs confirmed IDVS with GPU range work in each scene. They did not count the wide-read branch separately.

| Single paired runs, m07 → 0.0.3 | Throughput | CPU % | Peak MiB | Minimum available MiB |
| --- | ---: | ---: | ---: | ---: |
| God of War 2× | 50.21 → 50.20 FPS | 74.45 → 65.34 | 582.8 → 617.3 | 1,185.4 → 1,141.8 |
| Kirby at game speed | 59.90 → 59.94 VBlank/s | 119.42 → 115.87 | 1,539.76 → 1,565.21 | 374.6 → 346.0 |
| Crazy Taxi | 192.23 → 191.75 FPS | 197.03 → 190.41 | 437.1 → 450.1 | 1,431.4 → 1,425.1 |

God of War saved **12.2% relative CPU** but used **34.5 MiB more peak process memory**. All comparable RGB frames matched. Taxi had two skips in speed mode. The capped Kirby result hid a large loss in throughput. Each row is a separate run from the earlier mask series.

### Kirby follow-up, uncapped

| Configuration | VBlank/s | GPU interval, ms | Sum of passes, ms | Main pass, ms | CPU ms/VBlank |
| --- | ---: | ---: | ---: | ---: | ---: |
| m07 | 83.13 | 11.86 | 9.23 | 8.38 | 17.70 |
| Full package | 73.10 | 13.53 | 9.05 | 8.20 | 17.59 |
| IDVS, index scan on CPU | 72.71 | 13.60 | 8.96 | 8.12 | 18.31 |
| m07 repeat | 82.95 | 11.88 | 9.23 | 8.38 | 17.68 |
| m07 with tiler deferral disabled | 75.02 | 13.18 | 9.12 | 8.28 | 18.27 |
| IDVS dependency interval 32 | 72.44 | 13.65 | 8.99 | 8.15 | 18.40 |

1. Moving the scan back to the CPU did not recover the **12.1%** loss.
2. Upstream [defers separate tiler jobs by two draws](https://github.com/bmdhacks/malisx2/commit/c5448d4dbc9a5ac5d9e45691df15d0064f5a705d). IDVS combines work into one indexed vertex job. It loses this particular reordering opportunity.
3. Disabling only that deferral in m07 reproduced much of the loss. Total GPU interval rose by 1.30 ms while the main pass became slightly shorter. This supports a scheduling explanation. Timestamp differences cannot measure idle cycles directly.
4. Increasing the IDVS dependency interval to 32 did not help. This is separate from changing the number of draws deferred in m07. Depths 4 and 8 on the separate-job path remain untested.

Related upstream work covers [redundant dependencies](https://github.com/bmdhacks/malisx2/commit/c84ab46c6bba3c797b0e8e71963d64851d8fbb38), [adaptive overlap](https://github.com/bmdhacks/malisx2/commit/5bbf0a0595423bedd03d94345a921f9599f6d6dd) and [signal selection](https://github.com/bmdhacks/malisx2/commit/b4aad2a2015fd70e3e04354bce6749214a2940f6). For a future experiment, keep the same cache, geometry path and thermal window and vary only the deferral depth. Compare CPU per VBlank, total GPU interval and peak memory together.

## Open work

| Candidate | What would justify another test |
| --- | --- |
| Vertex FAU and the two-level tiler | Repeat m07 with one switch removed at a time, in alternating order. Test after cooling, particularly in Kirby. The original leave-one-out tests used m15. |
| Full AFBC | Recheck God of War and uncapped GT while measuring the cost of padded small images. D32 depth compression and [GBM output compression](https://github.com/ROCKNIX/distribution/blob/next/projects/ROCKNIX/packages/graphics/vulkan-wsi-layer/patches/z-05-wsialloc-allocate-afbc-through-libgbm.patch) are different, untested paths. |
| Command blocks and [CPU shadow copies](https://github.com/zenmode-adri/Zenith/blob/c8f9cd83d426ecceffcd4033e863d882e74f09a8/projects/ROCKNIX/packages/graphics/mesa/patches/RK3326/003-panfrost-index-shadow.patch) | Measure actual pressure and invalidation on a constrained target before spending RAM to save CPU cycles. |
| Constant reuse and early depth | Prove lifetime and synchronization for reused data. Test depth export elimination independently on a scene with real overdraw. |
| Linux integration | [Frequency balancing](https://github.com/mamaich/dArkOS_rg52mini/blob/master/scripts/gpu-cpucap), [memory reclaim](https://github.com/ROCKNIX/distribution/pull/3609), [driver selection](https://github.com/mamaich/dArkOS_rg52mini/blob/master/vk-driver-select/vulkan.conf), [isolated drivers](https://github.com/Utility-Muffin-Research-Kitchen/Leaf/pull/13) and [resume behavior](https://github.com/ROCKNIX/distribution/pull/3301) were source-review leads only. No OS changes shipped. |

### Reproduction boundary

The source [snapshot](https://github.com/artmanul7/MaliDS/commit/8b65dd00e95f5738de52c6169cbf569adc2eb484) contains the selected driver switches and a patch for the pinned compiler. The Android ARM64 library built from a clean staging tree. All five patched Mesa files matched the compiler used for the tests after normalizing line endings. The source export removes benchmark logging, sets m07 as the default and limits the tiler switch to v7. The historical tests used instrumented builds. The exported library has not been rerun on hardware and is not claimed to be byte-identical.

To compare another fork, record the base driver and compiler commits, mask, emulator revision, resolution, cache state, frame limiter, CPU/GPU frequency limits, temperature and memory window. Compare at equal output first, then uncapped. A short cold-cache test, a steady-state run and an allocation peak answer different questions.
