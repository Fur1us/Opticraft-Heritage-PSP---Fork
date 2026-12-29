# Project Context: OptiCraft Heritage — PSP

## Overview
- **Name:** OptiCraft Heritage (CMake project `OptiCraftHeritage`, version 1.2.5)
- **Description:** Clean-room C++17 reimplementation of classic Minecraft-era gameplay, targeting the Sony PSP (Allegrex) via PSPSDK.
- **Status:** Active development — bug fixing and performance optimization. In-world gameplay is exercised on real hardware; stability and frame pacing are the open problems.
- **Owner:** Solo developer.

## Problem & Goals
- **Problem:** No faithful, native, everyday-playable Minecraft experience on the PSP.
- **Goals:**
  - Iron out all known bugs.
  - Reach stable, acceptable performance for everyday play on real PSP hardware (**target: stable 60 FPS**).
  - Feel like a proper PSP game: responsive controls, clean menu navigation, no crashes.
  - For performance changes make non behavior changing alterations to the code. Keep the behavior, feel and gameplay unaffected to the best deegree of your abilities.
- **Non-goals:**
  - Desktop feature parity on PSP. Infinite worlds are unavailable; PSP supports Old (256×256), Legacy (864×864), and Superflat (editable stack, ≤8 layers, ≤128 blocks).
  - Online play on PSP (`__PSP__` / `NO_NETWORK` paths; `JavaNetwork.cpp` excluded from the PSP target; `BedrockCrypto` and `DnsSrv` compiled out).
  - Audio on PSP (`NO_SOUND=1`; `pspaudio` is linked but sound is compiled out).

## Target Hardware
- **Primary:** PSP-3000 (Brite) — 64 MB RAM via `MEMSIZE 1`, running at **333 MHz CPU / 166 MHz bus** (`scePowerSetClockFrequency(333, 333, 166)`).
- **Stretch:** PSP-1000 (32 MB) — memory budget must fit 32 MB. `Runtime_psp.cpp` detects the memory class (`sceKernelTotalFreeMemSize`) and notes Slim/Brite/Go/Street get up to 64 MB.
- **Testing:** Real hardware only. PPSSPP optional for fast iteration, not source of truth.
- **Display:** 480×272, GU hardware renderer, no shaders.

## Tech Stack
- **Language:** C++17 (`CXX_STANDARD 17`, `CXX_EXTENSIONS NO`), C for fdlibm/zlib.
- **SDK / toolchain:** PSPSDK (`psp-gcc`, `psp-g++`, `psp-strip`, `psp-fixup-imports`, `mksfoex`, `pack-pbp`, `psp-prxgen`). `PSPDEV` env var (default `/usr/local/pspdev`).
- **Build system:** CMake ≥ 3.21 + Ninja, driven by `CMakePresets.json` and `tools/build_psp.sh`.
- **Graphics:** SDL2 + GL/GLU on top of PSPSDK GU (links `SDL2main SDL2 GL GLU`), plus direct GU calls (`pspgu`, `pspge`, `pspdisplay`). Direct display-list rendering (`sceGuStart(GU_DIRECT, ...)`).
- **Other PSPSDK libs:** `pspvram`, `pspvfpu`, `pspctrl`, `psppower`, `pspaudio`, `psphprm`, `z`, `m`, `stdc++`, `atomic`.
- **Third-party:** zlib + minizip (`.pak`/`.ocproto` archives), mbedcrypto (linked; network compiled out on PSP), stb_image, miniaudio (headers present).
- **Assets:** MCPK `.pak` archives (`assets.pak`, `newfeatures.pak`, `proto.pak`) built by `build_assets_gui.py` / `scripts/make_pak.py`.

## Build & Run (PSP)
**Preferred:** `tools/build_psp.sh` (WSL-aware — redirects to `/tmp/opticraft_psp_build` when sources are on a Windows drive for 5–10× faster builds; enables ccache; stages `EBOOT.PBP` to repo root and `bin/psp/`; stages `OptiCraft.prx` when `MC_LOG_LEVEL=2`; stages `assets.pak` beside the exe).

```bash
export PSPDEV=/path/to/pspdev        # default /usr/local/pspdev
bash tools/build_psp.sh              # game build, MC_LOG_LEVEL=0, vertex lighting OFF
bash tools/build_psp.sh -DPSP_BOOT_TEST=ON        # hardware probe (display + pad)
MC_LOG_LEVEL=2 bash tools/build_psp.sh            # PSPLINK diagnostic build (also emits OptiCraft.prx)
MC_LOG_LEVEL=1 bash tools/build_psp.sh            # in-world heartbeat + psp.* telemetry
PSP_VERTEX_LIGHTING=ON bash tools/build_psp.sh    # experimental single-pass terrain lighting