#pragma once

#include <cstdint>
#include "platform/PlatformConfig.h"

enum class PlatformRenderPhase
{
    Sky = 0,
    Frustum,
    Build,
    Opaque,
    Entities,
    Translucent,
    Hand,
    Hud,
    // Appended, not inserted: PS2's static_cast dispatch (Profiler_PS2.cpp ->
    // ps2_perf_add_render_phase) indexes this enum directly, so reordering the
    // values above would silently relabel their samples. Both are sub-phases of
    // Entities, not siblings of it; see Ps2RenderPhase.h. Wii and PC implement
    // platformProfileRenderPhaseEnd as a no-op and ignore them.
    EntityDraw,
    TileEntityDraw,
    // Sub-phases of Hud, on the same terms as the two above: nested inside it,
    // not siblings. Hud minus all three is the frame/crosshair/status setup.
    HudItems,
    HudText,
    HudHints
};

enum class PlatformPopulatePhase
{
    Total = 0,
    Lakes,
    Dungeons,
    Fillers,
    Ores,
    Decoration,
    Springs,
    Snow,
    // Appended, not inserted: PS2's static_cast dispatch (Profiler_PS2.cpp) and
    // Wii's (Profiler_WII.cpp, bounds-checked at 8) both index this enum
    // directly, so reordering existing values would silently relabel their
    // samples. Wii ignores this one (its bound check is `< 8`); it was never
    // wired to a distinct bucket there either, so nothing regresses.
    Structures
};

std::uint32_t platformProfileRenderPhaseBegin();
void platformProfileRenderPhaseEnd(std::uint32_t start, PlatformRenderPhase phase);
void platformProfileTickPhase(const char* name, long long ns);
void platformProfileTickPhaseDumpAndReset();
void platformProfileChunkBuild(long long ns, int vertices);
void platformProfileChunkMeshPass(int pass, long long ns, int vertices);
void platformProfileSnowColumn(bool icePlaced, bool snowPlaced, int notifyCalls);
void platformProfilePopulatePhase(PlatformPopulatePhase phase, long long ns);

void platformProfileChunkLoad(long long ns);
void platformProfilePopulate(long long ns);
void platformProfileGenerate(long long ns);
void platformProfileMesh(long long ns);
void platformProfileUnloadSave(long long ns);
void platformProfileTickUpdates(long long ns);
void platformProfileTickQueue(long long size);
void platformProfileMobSpawn(long long ns);
void platformProfileSaveWorldInfo(long long ns);
void platformProfileMapStorage(long long ns);
void platformProfileChunkEvict(long long ns);

#if PLATFORM_PSP
struct PlatformPspMeshProfile
{
    std::uint64_t rebuildAttempts = 0;
    std::uint64_t completedBuilds = 0;
    std::uint64_t deferredBuilds = 0;
    std::uint64_t sameSectionRebuilds = 0;
    std::uint64_t dirtyMarks = 0;
    std::uint64_t dirtyWhilePending = 0;
    std::uint64_t fastFaces = 0;
    std::uint64_t fallbackFaces = 0;
    std::uint64_t rebuildTimeNs = 0;
};

std::uint64_t platformPspMeshProfileWindowId();
void platformProfilePspMeshBuild(long long ns, bool completed, bool deferred, bool repeated);
void platformProfilePspMeshDirty(bool alreadyPending);
void platformProfilePspFaceEmission(bool fastPath);
PlatformPspMeshProfile platformTakePspMeshProfile();
#endif

#ifdef PS2_PLATFORM
// Monotonic chunk-build counter for the perf harness; not reset with the
// periodic report counters.
extern "C" unsigned long ps2_perf_total_chunk_builds();
#endif
