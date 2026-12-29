# OptiCraft Heritage (PSP) — Self-Contained LLM Handoff

Use this document alongside `Context.md` and `PSP_OPT_LOG.md` when continuing work in a web-based LLM without direct repository access.

---

## 1. Project & Hardware Constraints
- **Project:** OptiCraft Heritage (C++17 Minecraft 1.2.5-era clean-room reimplementation).
- **Target Hardware:** Real **PSP-3000** (64 MB RAM via `MEMSIZE 1`, CPU **333 MHz**, bus **166 MHz**, 480×272 GU via SDL2 + `pspGL` OpenGL ES 1.1 + direct GU/VBOs). PSP-1000 (32 MB) is a stretch target.
- **Target Performance:** Stable **60 FPS** minimum with **Fancy graphics, sky, clouds, and `desiredSwapInterval = 1`** enabled.
- **Hard Rules:**
  - Real PSP hardware is the only source of truth (not PPSSPP).
  - Keep gameplay, feel, and visuals behavior-preserving.
  - **Do NOT** re-try: `desiredSwapInterval = 2` or `0`, lowering `PLATFORM_URGENT_MESH_BUDGET_MS` (`14 -> 4`), lowering urgent `pspSliceBudgetUs` (`14000 -> 4000`), or guarding `(urgentChunkCount == 1)` with `urgentSteps == 0` (all caused ghost blocks or tearing).

### Build Commands (WSL / PSPSDK)
```bash
MC_LOG_LEVEL=2 PSP_VERTEX_LIGHTING=ON bash tools/build_psp.sh   # Diagnostic build (with glGetError + nanoTime probes)
MC_LOG_LEVEL=0 PSP_VERTEX_LIGHTING=ON bash tools/build_psp.sh   # Release pacing build (no probe/log overhead)
```

---

## 2. Current Verified Baseline (`build=Dec 26 2026 12:43:39`, `MC_LOG_LEVEL=2`)
From the latest real-hardware `debug.log` (with `PSP_VERTEX_LIGHTING=ON`):
- **Framerate (walking):** `20.5–24.7 FPS` (`211–247 frames` per 10s window).
- **Frame time breakdown (10s walking window, e.g. Window 6: 247 frames in 10.03s):**
  - `render_ms = 5737 ms` (`~23.2 ms/frame`)
  - `tick_ms = 583 ms` (`~2.4 ms/frame`)
  - `swap_ms = 3584 ms` (`~14.5 ms/frame` — waiting for next 16.67 ms vblank after missing the first one)
  - Inside `World render phases` (`4643 ms` over 254 frames):
    - **`mesh_ms = 2272 ms` (~49% of world render)** — `psp.mesh_split`: `stream=226(cpu=1374, up=123)`, `urgent=23(cpu=414, up=30)`, `yielded=210`.
    - **`opaque_ms = 1004–1408 ms`** — `1859–3428` sections (`~8–14` sections/frame, `~50–88` draw calls/frame, `~20k–58k` vertices/frame).
    - **`other_ms = 693–1594 ms`** — `pre_mesh_ms=415–817`, `frustum_ms=113–181`, `sky_ms=85–300`, `clouds_ms=51–202`, `hand_ms=97–210`, `particles_ms=22–160`.
    - **`entities_ms = 72–112 ms`** (with one `1534 ms` spike in Window 2).
- **Memory:** `worldload end used=9427KB free=41KB maxKernel=512KB` (very tight at world entry).

---

## 3. Architecture & Hot-Path Map (For Reasoning Without Repo Access)

### A. Frame Loop & VSync (`src/client/Minecraft.cpp`, `src/net/minecraft/src/EntityRenderer.cpp`)
- `EntityRenderer` runs with `desiredSwapInterval = 1` (line ~1591). Any frame whose `tick + render` exceeds `16.67 ms` drops to the `33.33 ms` vblank (30 FPS) or `50 ms` (20 FPS), with the spare time showing up in `swap_ms`.
- `EntityRenderer.cpp` has temporary `psp.hand` (>20 ms) probes at lines ~1226 and ~2726.

### B. Terrain Meshing & Slicing (`src/net/minecraft/src/WorldRenderer.cpp`)
- Each `WorldRenderer` covers a 16×16×16 section with two passes (`pass 0` opaque, `pass 1` translucent).
- On PSP, `WorldRenderer::updateRenderer()` slices builds using:
  - `pspSliceBudgetUs = urgentRebuild ? 14000ULL : 2000ULL` (line ~733).
  - **Known bottleneck:** The budget check `if (y + 1 < y1 && (getMonotonicMicros() - pspSliceStartUs) >= pspSliceBudgetUs)` only runs **once per Y-layer** (line ~946). Because a dense 16×16 Y-layer takes ~6–7 ms, streaming slices average **`~6.1 ms/slice`** instead of `2 ms`.
- Block loop uses `exposedCubeFaceMask()` + `renderSimpleOpaqueCubeFast()` for simple opaque cubes, and `renderBlockByRenderType()` for others.
- Under `MC_LOG_LEVEL >= 2`, `psp.mesh_dbg` samples `System::nanoTime()` inside the inner block loop (`s_dbgMaskCalls`, `s_dbgSimpleCount`, `s_dbgNonSimpleCount`).
- Built geometry is recorded into a staging PSP display list (`renderBeginTerrainStagingList` / `renderResumeTerrainStagingList` / `renderCommitTerrainStagingList`) and uploaded to a compacted VBO (24-byte vertices: `u, v, color, x, y, z`, quads expanded to triangles).

### C. Urgent Rebuild & Lighting Scope (`src/net/minecraft/src/RenderGlobal.cpp`, `World.cpp`, `Chunk.cpp`, `LightingDirtyRegions.cpp`)
- Player block edits enter `World::PlayerEditMarkScope` (`markingFromLighting = false`), causing `RenderGlobal::markBlocksForUpdate()` to mark affected renderers `urgentRebuild = true`.
- Light propagation (`World::updateLightByType`, `LightingDirtyRegions::flush()`, `Chunk::generateSkylightMap()`, `Chunk::relightBlock()`) must run inside `World::LightingMarkScope` (`markingFromLighting = true`) so light updates go to the streaming lane instead of `urgentRebuild`.
- `RenderGlobal::updateRenderers()` drains urgent chunks (with an unguarded `urgentChunkCount == 1` bypass, up to `PLATFORM_URGENT_MESH_STEP_CAP = 64`), and logs a 10s `psp.urgent` summary.

### D. PSP GL Backend (`src/platform/RenderAPI_GL.cpp`, `src/net/minecraft/src/GLAllocation.cpp`)
- PSP does not have native OpenGL display lists; `RenderAPI_GL.cpp` emulates them in `s_pspLists` (`PspDisplayList` vector of commands + `RenderCapturedMesh` + optional VBO IDs).
- `renderCallDisplayLists()` batches terrain replay (`s_pspMeshBatchActive = true`), caches bound texture & VBO, and resets client states + `glColor4f(1,1,1,1)` at batch end.
- **Recently fixed (already in tree):**
  - `PspDisplayList::reservedForStaging` prevents `renderGenerateDisplayLists()` / `renderDeleteDisplayLists()` from colliding with `s_pspTerrainStagingSlots` (which caused `ModelRenderer` lists like sheep to be overwritten by terrain chunks after world load).
  - `GLAllocation::deleteDisplayLists()` uses `findDisplayListPair()` on PSP so `[base, count]` counts aren't matched as list bases.
  - `RenderLiving.cpp` skips `OpenGlHelper::lightmapTexUnit` `Texture2D` toggles on PSP (PSP only has `GL_TEXTURE0`).
- **Diagnostic overhead under `MC_LOG_LEVEL=2`:** `mcGlErrProbe()` calls `glGetError()` after `renderBindTexture`, `renderEnable`/`renderDisable`, `renderClear`, etc. (logging `[W][gl.err] 0x500 ...`). Also `renderTextureSubImageRgba()` currently early-returns on PSP (line ~685) because `glTexSubImage2D` returned `0x500` and took 100ms+.

### E. Platform Tuning & Memory (`src/platform/tuning/PlatformGameTuning.h`, `ClientPlatformPolicy_PSP.cpp`)
- `PLATFORM_RENDERER_UPDATE_CANDIDATES_PER_FRAME = 3`, `PLATFORM_MAX_RENDERER_UPDATES_PER_FRAME = 1`, `PLATFORM_URGENT_MESH_BUDGET_MS = 14`.
- `PLATFORM_SHEEP_WOOL_LOD_DISTANCE_SQ = 256.0f` (16 blocks).
- `ClientPlatformPolicy_PSP.cpp`: `releaseWorldEntryAssets()` and `preloadStartupTextures()` are currently empty no-ops (unlike PS2, which frees menu panorama/logo textures in `releaseWorldEntryAssets()`).

---

## 4. How to Read `debug.log`
- **`In-world heartbeat`:** 10s totals (`frames`, `render_ms`, `tick_ms`, `swap_ms`, `other_ms`). Note: `ticks` is **cumulative `ticksRan`** — subtract the previous window's `ticks` to get ticks in that 10s window.
- **`World render phases`:** 10s breakdown (`mesh_ms`, `opaque_ms`, `entities_ms`, `translucent_ms`, `other_ms`, `opaque_sections`, `draw_calls`, `vertices`, `same_section_rebuilds`, `dirty_marks`, `dirty_pending`).
- **`psp.mesh_split`:** Separates `stream` vs `urgent` slice counts, `cpu` ms, `up` (upload) ms, and `yielded` count.
- **`psp.urgent`:** 10s summary of player-edit urgent rebuilds (`marks`, `frames`, `chunks`, `done`, `max_steps`, `total_ms`, `max_ms`).

---

## 5. Prioritized Next Optimizations & Exact Files to Request
If you need to inspect code before proposing a patch, ask the user to paste the relevant file(s):
1. **Check `pspSliceBudgetUs` per Z-row (not just per Y-layer) for streaming rebuilds** — ask for `src/net/minecraft/src/WorldRenderer.cpp` (lines `690–1020`). Expected win: cut streaming slice CPU from `~6.1 ms` down toward `~2 ms`, saving `~4 ms/frame`.
2. **Free menu textures on world entry (`releaseWorldEntryAssets()`) & optionally preload `/misc/water.png`** — ask for `src/platform/ClientPlatformPolicy_PSP.cpp` and `ClientPlatformPolicy_PS2.cpp`. Raises `worldload end` free RAM above `41KB`.
3. **Test `MC_LOG_LEVEL=0`** — removes `mcGlErrProbe` (`glGetError()`), `psp.mesh_dbg` `nanoTime()` sampling, and phase logging overhead to measure true 30 FPS pacing.
4. **Investigate urgent rebuild spikes (`max_ms=141.20 ms` across `max_steps=5`) & `opaque_ms` (`~4–6 ms/frame`)** — ask for `src/net/minecraft/src/RenderGlobal.cpp` (`updateRenderers`, lines `2850–3000`, and `renderSortedRenderers`).
