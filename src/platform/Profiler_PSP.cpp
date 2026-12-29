#include "platform/Profiler.h"

#ifdef PSP_PLATFORM

#include <cstdint>
#include <cstdio>
#include <cstring>

namespace
{
PlatformPspMeshProfile pspMeshProfile;
std::uint64_t pspMeshProfileWindowId = 1;

struct PspTickPhase
{
    char name[24];
    std::uint64_t sumNs;
    std::uint32_t count;
};

constexpr int kMaxPspTickPhases = 32;
PspTickPhase g_pspTickPhases[kMaxPspTickPhases] = {};
int g_pspTickPhaseCount = 0;

PspTickPhase *findOrAddPspTickPhase(const char *name)
{
    for (int i = 0; i < g_pspTickPhaseCount; ++i)
    {
        if (std::strcmp(g_pspTickPhases[i].name, name) == 0)
            return &g_pspTickPhases[i];
    }
    if (g_pspTickPhaseCount >= kMaxPspTickPhases)
        return nullptr;
    PspTickPhase *phase = &g_pspTickPhases[g_pspTickPhaseCount++];
    std::strncpy(phase->name, name, sizeof(phase->name) - 1);
    phase->name[sizeof(phase->name) - 1] = '\0';
    phase->sumNs = 0;
    phase->count = 0;
    return phase;
}
}

std::uint32_t platformProfileRenderPhaseBegin() { return 0; }
void platformProfileRenderPhaseEnd(std::uint32_t, PlatformRenderPhase) {}

void platformProfileTickPhase(const char *name, long long ns)
{
    if (name == nullptr || ns < 0)
        return;
    PspTickPhase *phase = findOrAddPspTickPhase(name);
    if (phase == nullptr)
        return;
    phase->sumNs += static_cast<std::uint64_t>(ns);
    phase->count += 1;
}

void platformProfileTickPhaseDumpAndReset()
{
    for (int i = 0; i < g_pspTickPhaseCount; ++i)
    {
        PspTickPhase &phase = g_pspTickPhases[i];
        if (phase.count > 0)
        {
            printf("[PERF] tick %-14s total_ms=%llu avg_us=%llu count=%u\n",
                   phase.name,
                   (unsigned long long)(phase.sumNs / 1000000ULL),
                   (unsigned long long)(phase.sumNs / 1000ULL / phase.count),
                   phase.count);
        }
        phase.sumNs = 0;
        phase.count = 0;
    }
}

void platformProfileChunkBuild(long long, int) {}
void platformProfileChunkMeshPass(int, long long, int) {}
void platformProfileSnowColumn(bool, bool, int) {}
void platformProfilePopulatePhase(PlatformPopulatePhase, long long) {}
void platformProfileChunkLoad(long long) {}
void platformProfilePopulate(long long) {}
void platformProfileGenerate(long long) {}
void platformProfileMesh(long long) {}
void platformProfileUnloadSave(long long) {}
void platformProfileTickUpdates(long long) {}
void platformProfileTickQueue(long long) {}
void platformProfileMobSpawn(long long) {}
void platformProfileSaveWorldInfo(long long) {}
void platformProfileMapStorage(long long) {}
void platformProfileChunkEvict(long long) {}

std::uint64_t platformPspMeshProfileWindowId()
{
    return pspMeshProfileWindowId;
}

void platformProfilePspMeshBuild(long long ns, bool completed, bool deferred, bool repeated)
{
    ++pspMeshProfile.rebuildAttempts;
    if (completed)
    {
        ++pspMeshProfile.completedBuilds;
        if (repeated)
            ++pspMeshProfile.sameSectionRebuilds;
    }
    if (deferred)
        ++pspMeshProfile.deferredBuilds;
    if (ns > 0)
        pspMeshProfile.rebuildTimeNs += static_cast<std::uint64_t>(ns);
}

void platformProfilePspMeshDirty(bool alreadyPending)
{
    ++pspMeshProfile.dirtyMarks;
    if (alreadyPending)
        ++pspMeshProfile.dirtyWhilePending;
}

void platformProfilePspFaceEmission(bool fastPath)
{
    if (fastPath)
        ++pspMeshProfile.fastFaces;
    else
        ++pspMeshProfile.fallbackFaces;
}

PlatformPspMeshProfile platformTakePspMeshProfile()
{
    const PlatformPspMeshProfile snapshot = pspMeshProfile;
    pspMeshProfile = PlatformPspMeshProfile{};
    ++pspMeshProfileWindowId;
    if (pspMeshProfileWindowId == 0)
        pspMeshProfileWindowId = 1;
    return snapshot;
}

#endif // PSP_PLATFORM