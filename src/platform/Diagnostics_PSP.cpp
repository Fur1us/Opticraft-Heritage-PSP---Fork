#include "platform/Diagnostics.h"

#ifdef PSP_PLATFORM
#include <malloc.h>
#include <pspsysmem.h>
#include "platform/Log.h" // or whichever header defines MC_LOG_INFO

const char* platformOomDiagnosticLine(int index)
{
    (void)index;
    return "";
}

void platformMemoryCheckpoint(const char* tag)
{
    struct mallinfo mi = mallinfo();
    const unsigned int maxKernel = sceKernelMaxFreeMemSize();
    MC_LOG_INFO("memory", "%-24s used=%uKB free=%uKB maxKernel=%uKB\n",
                tag ? tag : "checkpoint",
                static_cast<unsigned int>(mi.uordblks) / 1024u,
                static_cast<unsigned int>(mi.fordblks) / 1024u,
                maxKernel / 1024u);
}

void platformHardwareCheckpoint(const char* tag)
{
    (void)tag;
}

long platformHeapFreeKb()
{
    struct mallinfo mi = mallinfo();
    return (static_cast<long>(mi.fordblks) + static_cast<long>(sceKernelMaxFreeMemSize())) / 1024;
}

void platformCaptureBadAlloc()
{
    platformMemoryCheckpoint("bad_alloc");
}

#endif // PSP_PLATFORM