#pragma once

#ifdef PSP_PLATFORM

namespace PspBootstrap
{
    void init();
    void runBootTest();
    void shutdown();
    void requestExit();
    bool isRunning();
    void setCpuClock(int cpuMhz, int busMhz);
    void log(const char* message);
}

#endif // PSP_PLATFORM
