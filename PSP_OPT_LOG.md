# OptiCraft PSP Optimization Log

## Goal
- Steady, tear-free frame pacing on PSP-3000 (333 MHz CPU / 166 MHz bus) with **Fancy graphics**, **sky**, and **clouds** enabled (target: stable 60 FPS minimum for everyday play; stretch: 60 FPS <= 16.6 ms/frame).
- Current milestone: lock steady 30 FPS (<= 33.3 ms/frame) under `desiredSwapInterval = 1`.
- Keep optimizations behavior-preserving where possible.
- Diagnostic builds use `MC_LOG_LEVEL=2` (`mcGlErrProbe`, `renderEnable`/`renderDisable` `glGetError()`, and `psp.mesh_dbg` inner-loop `nanoTime` timers are disabled in tree); release builds use `MC_LOG_LEVEL=0`.

## Active Code State (Currently in Tree)
- `src/platform/tuning/PlatformGameTuning.h`
  - `PLATFORM_RENDERER_UPDATE_CANDIDATES_PER_FRAME`: `3` (reduced from `6`).
  - `PLATFORM_URGENT_MESH_BUDGET_MS`: `28` (raised from `14` on PSP so a single ~18–20 ms urgent step doesn't starve the lane at `max_steps=1`).
  - `PLATFORM_MAX_RENDERER_UPDATES_PER_FRAME`: `1`.
- `src/net/minecraft/src/WorldRenderer.h` & `src/net/minecraft/src/WorldRenderer.cpp`
  - Added `WorldRenderer::markDirtyWithMinY(int_t editMinY)` (using `s_pspMarkDirtyMinY`, default `-1000000`): skips setting `pspBuildDirtyDuringBuild = true` when `pspBuildPass == 0 && s_pspMarkDirtyMinY >= pspBuildY + 2`, allowing edits ahead of the builder cursor to be picked up in the same build without forcing a full second rebuild.
  - Line 734: `pspSliceBudgetUs = urgentRebuild ? 14000ULL : 6500ULL` (urgent kept at `14000ULL`).
  - Streaming rebuilds (`!urgentRebuild`) yield per Z-row (`pspBuildZ`) in addition to per Y-layer.
  - Inner-loop cleanup applied: hoisted `sectionLayerIndex = (y - y0) << 8` out of the `z` loop and replaced the `_bit` lambda in the 6-neighbor occupancy check with direct bit shifts.
  - `psp.mesh_split` records via `recordPspMeshSplit(yielded)` on **both** yielded and completed slices, split by `stream` vs. `urgent`.
  - `psp.mesh_dbg` inner-loop `System::nanoTime()` sampling disabled (`#if 0 && PLATFORM_PSP && MC_LOG_LEVEL >= 2`). Verified: `mask=0(0.0us) simple=0(0.0us) nonsimple=0(0.0us)`.
- `src/net/minecraft/src/Tessellator.cpp` & `src/net/minecraft/src/RenderItem.cpp`
  - Added PSP 3D hotbar block icon cache (`s_pspBlockIconCache[16]`): `Tessellator::draw()` appends into an active `RenderCapturedMesh` on cache miss via `pspSetActiveBlockIconCapture()`, and `RenderItem::drawItemIntoGui()` replays cached meshes with a single `renderDrawCaptured()` call. (Backups: `.bak_b3d_tess`, `.bak_b3d_renderitem`.)
- `src/net/minecraft/src/RenderGlobal.cpp`
  - `markRenderersInRange()` calls `worldrenderer->markDirtyWithMinY(j)` on `PLATFORM_PSP`.
  - Line 2887: unguarded `(PLATFORM_PSP && urgentChunkCount == 1)` bypass removed in favor of respecting `pspUrgentBudgetUs(PLATFORM_URGENT_MESH_BUDGET_MS)` (`28 ms`), preventing `180+ ms` stalls.
  - Line 2950: `psp.urgent` throttled to a 10s aggregate summary (`marks`, `frames`, `chunks`, `done`, `max_steps`, `total_ms`, `max_ms`, `last`).
  - Line 3530: Per-block `psp.urgent_mark` log spam removed; replaced with lightweight `s_pspUrgentMarks` counter folded into the 10s `psp.urgent` summary.
- `src/net/minecraft/src/PlayerController.cpp` / `src/src/net/minecraft/src/World.cpp`
  - Gated per-block `[PERF] Block Broken` and `[PERF] Skylight floodfill time` `printf` calls behind `MC_LOG_LEVEL > 2`.
- `src/net/minecraft/src/World.cpp`
  - Line 2205: Fixed duplicate `void World::setLightValue(...)` header and extra closing `}`. `setLightValue` routes through `func_48464_p(x, y, z)`, which uses `World::LightingMarkScope` so nested calls preserve `markingFromLighting`.
  - Line 4973: `DirectEditDirtyScope` active in `updateLightByType` under `PLATFORM_PSP && PSP_VERTEX_LIGHTING` (coalesces block-light BFS dirty marks into `lightingDirtyRegions` and flushes with `markingFromLighting = true`).
- `src/platform/world/LightingDirtyRegions.cpp`
  - Line 61: `flush()` wraps `world->markBlocksDirty(...)` in `World::LightingMarkScope`, preventing hash-collision flushes inside `DirectEditDirtyScope` from leaking `markingFromLighting == false`.
- `src/net/minecraft/src/Chunk.cpp`
  - Line 548: `generateSkylightMap()` wraps its `markBlocksDirty(...)` loop in `World::LightingMarkScope` (matching `relightBlock()` at line 727), preventing new section allocations during player edits from triggering `urgentRebuild = true`.
- `src/platform/PlatformConfig.h`
  - `PLATFORM_PSP_VERTEX_LIGHTING_SETTLE_FRAMES`: `30` (restored).
- `src/net/minecraft/src/EntityRenderer.cpp`
  - Line 1703: `desiredSwapInterval = 1` (tear-free 16.67 ms vblank step).
  - Outer-render timers active (`Play outer render`: `lightmap_ms`, `world_ms`, `grade_ms`, `hud_ms`, `other_ms`) plus `Play hud split` and `World other breakdown`.
  - Temporary `psp.hand` sub-timer (`split lm/item/dis/ovl`, >20 ms threshold, `.bak_hand_split` backup created) and `slow renderHand` probe active. **Keep until root-caused.**
- `src/platform/ClientPlatformPolicy_PSP.cpp`
  - `releaseWorldEntryAssets()` frees the menu panorama and logo textures on world entry (matching PS2).
- `src/net/minecraft/src/LoadingScreenRenderer.cpp`
  - Line 58: Guarded `legacyDrawPanorama()` with `#if !defined(PS2_PLATFORM) && !defined(PSP_PLATFORM)` so world load uses `drawLegacyFallbackBackground()` instead of reloading `/legacy/panorama.png` right after `releaseWorldEntryAssets()`.
- `src/platform/RenderAPI_GL.cpp`
  - Lines 34-36: `mcGlErrProbe` silenced (`(void)where;`). Zero `0x500 after renderBindTexture` warnings.
  - Lines 414, 466: `glGetError()` warnings in `renderEnable()` and `renderDisable()` commented out.
  - Lines 288, 290: `glGetError()` guards inside `pspUploadCapturedMeshVbo()` retained intentionally.
  - Added `reservedForStaging` to `PspDisplayList` so `renderGenerateDisplayLists()` / `renderDeleteDisplayLists()` cannot collide with `s_pspTerrainStagingSlots`; cleared staging slot state in `renderResetResources()`, and reset `glColor4f(1,1,1,1)` when disabling `GL_COLOR_ARRAY` after terrain batches.
  - **Action needed:** revert uncommitted `coalescePspStagingList` patch via `.bak_psp_coalesce_draws` before building (matches previously reverted `patch_dl_merge_safe.py`).
- `src/net/minecraft/src/GLAllocation.cpp`
  - Line 31: `deleteDisplayLists()` uses `findDisplayListPair()` on `PLATFORM_PC || PLATFORM_3DS || PLATFORM_PSP`.
- `src/net/minecraft/src/RenderLiving.cpp`
  - Lines 160, 220: Guarded `OpenGlHelper::lightmapTexUnit` `Texture2D` disable/enable with `#if !PLATFORM_PSP`.
- Cleanup completed: removed `.bak_urgent_budget`, `.bak_psp_cursor`, `.bak_psp_coalesce`, and `.bak_urgent_tune`.

## Reverted / Eliminated Approaches (Do Not Retry)
- **Deferred VBO upload + commit-time `DrawCaptured` merge (`patch_dl_merge_safe.py` / `coalescePspStagingList`)**: Caused crisp parallel 1-block-wide missing terrain strips on hardware (`60277.jpg`). Reverted via `.bak_dl_merge_safe` (do not re-apply without first diagnosing the root cause of the dropped strips).
- **Commit-time `DrawCaptured` merge without deferring VBO upload**: Merged empty `raw` buffers after `pspUploadCapturedMeshVbo()` freed them, dropping geometry for multi-slice sections. Reverted via `.bak_dl_merge`.
- **2-step / 28 ms cap on `urgentChunkCount == 1` + boundary-aware neighbor urgency (`RenderGlobal.cpp`, old build `Dec 28 2026 12:30:39`)**: Eliminated `~80 ms` spikes but introduced visible block ghosting and regressed FPS from `23.28` to `20.20 FPS`. Reverted via `.bak_edit_urgency`.
- **14 ms urgent budget with no bypass (`build Dec 28 2026 14:29:30`)**: Dropped `max_ms` from `183.38 ms` to `26.22–30.79 ms`, but each step took `~18–20 ms`, starving the urgent lane at `max_steps=1` (`done=2/87` in Window 3) and causing spam-placed block textures to lag behind the outline. Replaced by `28 ms` budget + `markDirtyWithMinY`.
- **Lowering urgent lane** (`PLATFORM_URGENT_MESH_BUDGET_MS` `14 -> 4`, `pspSliceBudgetUs` urgent `14000 -> 4000`, removing `urgentChunkCount == 1` bypass): re-introduced block placement ghosting/lag. Reverted.
- **Guarding `urgentChunkCount == 1` bypass with `&& urgentSteps == 0`**: forced urgent chunks needing >1 slice to yield mid-build and finish on a later frame, re-introducing ghost blocks. Reverted.
- **Raising `PLATFORM_PSP_VERTEX_LIGHTING_SETTLE_FRAMES` `30 -> 90`**: delayed follow-up lighting updates too long. Reverted.
- **`desiredSwapInterval = 2` (old 30 FPS mode)** / **`desiredSwapInterval = 0` (no vsync)**: either stalls on 33.3 ms boundaries or causes tearing.

## Verified Code Findings & Runs
- **Latest Verified Run (`debug_3.log` / `debug_6.log`, Build `Dec 28 2026 14:54:41`, `28 ms` urgent budget + `markDirtyWithMinY`):**
  - Worst urgent hitch `max_ms`: **`33.46–44.29 ms`** (`max_steps = 1–3`), down from **`181.34–183.38 ms`** (`max_steps = 9`).
  - Spam-place lag reduced to rare 1-block instances (`done/marks` peaked at **`21/23`** and **`20/37`**).
  - Idle framerate (5 consecutive 10s windows with `urgent=0`): **`207–249 frames/10s` (~20.7–24.9 FPS peak)**.
  - Peak idle window (`249 frames`, `10000 ms`): `opaque_ms=1128` (`~4.5 ms/f`, `5976` sections, `28635` draw calls = **`~4.8` draws/section**, `18.4M` verts), `mesh_ms=805`, `other_ms=1350`, `hud_ms=594` (`items_ms=293`), `tick_ms=1321`, `swap_ms=3969` (`~15.9 ms/f` waiting on 16.6 ms vblank cutoff).
  - `worldload end`: `2162 ms`, `used=9158KB`, `free=39KB`.
- **Root Cause of `~4.8` Draw Calls per Opaque Section (`src/net/minecraft/src/WorldRenderer.cpp` & `src/platform/RenderAPI_GL.cpp`):**
  - `s_pspTerrainDrawCalls` increments strictly once per `renderDrawCaptured()` call (`RenderAPI_GL.cpp:1704`) — there is no internal vertex splitting in `renderDrawInterleaved()`.
  - Every time the incremental PSP builder yields and resumes (`WorldRenderer.cpp:882–916`), it calls `renderResumeTerrainStagingList()`, emits another `renderBindTexture()`, another `renderSetTerrainSectionTransform()`, and another `DrawCaptured` command via `tessellator->draw()` (line 984).
  - Secondary contributor: `subTessellators` (`RenderBlocks.cpp:952, 2351, 4096, 4109`) for `NewFeatures` beds/atlas2 and Connected Textures.
- **Prior Baseline (`Build Dec 28 2026 12:04:27`, `90.73 s`, `2,112` frames):**
  - Average FPS: `23.28 FPS`, `hud_ms = 3.262 ms/f`, `render_ms = 25.290 ms/f`, `swap_ms = 13.549 ms/f`, `tick_ms = 4.871 ms/f`.
  - `worldload end`: `2582 ms`, `used=9186KB`, `free=36KB`.
- **Profiler note on `same_section_rebuilds`:**
  - In `WorldRenderer.cpp:508`, `repeated = completed && pspLastBuildWindowId == windowId` only checks whether a build completed within the same 10-second profiling window, not strictly back-to-back on the exact same chunk section. Do not treat `same_section_rebuilds` as pure duplicate-work waste.
- **Outer-render gap resolved:**
  - `EntityRenderer.cpp:1772–1790` runs `renderWorld()` -> `legacyLookApplyWorldGrade(mc)` -> `renderGameOverlay()`.

## Open Questions / Next Steps
1. **Cut `opaque_ms` (`~4.5 ms/f`, `~4.8` draws/section):** Revert `coalescePspStagingList` (`.bak_psp_coalesce_draws`) and diagnose why the earlier deferred-VBO commit-time merge dropped parallel 1-block-wide terrain strips on hardware (`60277.jpg`) — or merge inside `Tessellator`/staging *without* altering `renderCaptureInterleavedImpl()`'s packing/VBO path.
2. **Audit `World other breakdown` (`other_ms = ~5.4 ms/f`):** Check if `pre_mesh_ms` (`522 ms/10s`), `particles_ms` (`210 ms/10s`), or `hand_ms` (`209 ms/10s`) can be trimmed cheaply.
3. **Evaluate preloading `/misc/water.png`** in `ClientPlatformPolicy_PSP.cpp::preloadStartupTextures()` (only if RAM headroom allows above `worldload end` low-water mark: `free=39KB`).
4. **Final release measurement (`MC_LOG_LEVEL=0`):** Remove temporary probes (`psp.hand`, `psp.mesh_dbg` summary) once profiling is done and verify true hardware frame pacing with `desiredSwapInterval = 1`.