#ifdef PSP_PLATFORM

#include "PspBootstrap.h"
#include <pspctrl.h>
#include <pspdisplay.h>
#include <pspgu.h>
#include <pspkernel.h>
#include <pspmoduleinfo.h>
#include <psppower.h>
#include <pspthreadman.h>
#include <cstdio>

#include "platform/Log.h"

PSP_MODULE_INFO("OptiCraft", 0, 1, 0);
PSP_MAIN_THREAD_ATTR(THREAD_ATTR_USER);
PSP_HEAP_SIZE_KB(-1);

namespace
{
    static volatile bool s_running = true;
    static FILE* s_logFile = nullptr;
    static unsigned int s_displayList[32768] __attribute__((aligned(16)));
    static unsigned int s_lastButtons = 0;
    static bool s_probeDisplayInitialized = false;

    int exitCallback(int, int, void*)
    {
        s_running = false;
        return 0;
    }

    int callbackThread(SceSize, void*)
    {
        const SceUID callbackId = sceKernelCreateCallback(
            "OptiCraft Exit Callback", exitCallback, nullptr);
        if (callbackId < 0)
        {
            MC_LOG_ERROR("psp", "Exit callback creation failed: %d\n", (int)callbackId);
            return 0;
        }

        const int result = sceKernelRegisterExitCallback(callbackId);
        if (result < 0)
        {
            MC_LOG_ERROR("psp", "Exit callback registration failed: %d\n", result);
            return 0;
        }

        MC_LOG_INFO("psp", "HOME exit callback registered\n");
        sceKernelSleepThreadCB();
        return 0;
    }

    void writeLog(const char* message)
    {
        std::fputs(message, stdout);
        std::fflush(stdout);
        if (s_logFile)
        {
            std::fputs(message, s_logFile);
            std::fflush(s_logFile);
        }
    }

    void initializeDisplay()
    {
        sceGuInit();
        sceGuStart(GU_DIRECT, s_displayList);
        sceGuDrawBuffer(GU_PSM_8888, (void*)0, 512);
        sceGuDispBuffer(480, 272, (void*)0x88000, 512);
        sceGuDepthBuffer((void*)0x110000, 512);
        sceGuOffset(2048 - (480 / 2), 2048 - (272 / 2));
        sceGuViewport(2048, 2048, 480, 272);
        sceGuDepthRange(65535, 0);
        sceGuScissor(0, 0, 480, 272);
        sceGuEnable(GU_SCISSOR_TEST);
        sceGuDepthFunc(GU_GEQUAL);
        sceGuEnable(GU_DEPTH_TEST);
        sceGuFinish();
        sceGuSync(0, 0);
        sceDisplayWaitVblankStart();
        sceGuDisplay(GU_TRUE);
        s_probeDisplayInitialized = true;
    }
}

namespace PspBootstrap
{
    void init()
    {
        s_running = true;
        s_lastButtons = 0;
        scePowerSetClockFrequency(333, 333, 166);
        sceCtrlSetSamplingCycle(0);
        sceCtrlSetSamplingMode(PSP_CTRL_MODE_ANALOG);

        const SceUID threadId = sceKernelCreateThread(
            "OptiCraft Callback Thread", callbackThread, 0x11, 0x1000,
            PSP_THREAD_ATTR_USER, nullptr);
        if (threadId < 0)
        {
            MC_LOG_ERROR("psp", "Callback thread creation failed: %d\n", (int)threadId);
        }
        else
        {
            const int result = sceKernelStartThread(threadId, 0, nullptr);
            if (result < 0)
            {
                MC_LOG_ERROR("psp", "Callback thread start failed: %d\n", result);
                sceKernelDeleteThread(threadId);
            }
        }

        writeLog("[PSP] runtime initialized\n");
    }

    void runBootTest()
    {
        s_logFile = std::fopen("ms0:/PSP/GAME/OptiCraft/debug.log", "w");
        if (!s_logFile)
            s_logFile = std::fopen("debug.log", "w");
        writeLog("[PSP] boot probe started\n");

        initializeDisplay();
        writeLog("[PSP] display initialized: 480x272\n");
        writeLog("[PSP] pad sampling initialized; press START to exit\n");
        unsigned int frame = 0;
        unsigned int lastHeartbeat = 0;
        SceCtrlData pad{};

        while (s_running)
        {
            sceGuStart(GU_DIRECT, s_displayList);
            const unsigned int phase = (frame / 90) % 3;
            const unsigned int colors[] = {
                static_cast<unsigned int>(GU_RGBA(18, 30, 58, 255)),
                static_cast<unsigned int>(GU_RGBA(18, 62, 50, 255)),
                static_cast<unsigned int>(GU_RGBA(62, 32, 54, 255))
            };
            sceGuClearColor(colors[phase]);
            sceGuClear(GU_COLOR_BUFFER_BIT | GU_DEPTH_BUFFER_BIT);
            sceGuFinish();
            sceGuSync(0, 0);
            sceDisplayWaitVblankStart();
            sceGuSwapBuffers();

            if (sceCtrlPeekBufferPositive(&pad, 1) > 0 && pad.Buttons != s_lastButtons)
            {
                char line[96];
                ::snprintf(line, sizeof(line),
                           "[PSP] pad buttons=0x%08lx analog=(%u,%u)\n",
                           static_cast<unsigned long>(pad.Buttons),
                           static_cast<unsigned int>(pad.Lx),
                           static_cast<unsigned int>(pad.Ly));
                writeLog(line);
                if ((pad.Buttons & PSP_CTRL_START) && !(s_lastButtons & PSP_CTRL_START))
                    s_running = false;
                s_lastButtons = pad.Buttons;
            }

            ++frame;
            if (frame - lastHeartbeat >= 300)
            {
                char line[64];
                ::snprintf(line, sizeof(line), "[PSP] frames presented=%u\n", frame);
                writeLog(line);
                lastHeartbeat = frame;
            }
        }
    }

    void shutdown()
    {
        s_running = false;
        if (s_probeDisplayInitialized)
        {
            sceGuDisplay(GU_FALSE);
            sceGuTerm();
            s_probeDisplayInitialized = false;
        }
        writeLog("[PSP] application shutdown\n");
        if (s_logFile)
        {
            std::fclose(s_logFile);
            s_logFile = nullptr;
        }
        sceKernelExitGame();
    }

    void requestExit()
    {
        s_running = false;
    }

    bool isRunning()
    {
        return s_running;
    }

    void setCpuClock(int cpuMhz, int busMhz)
    {
        scePowerSetClockFrequency(cpuMhz, cpuMhz, busMhz);
    }

    void log(const char* message)
    {
        if (message)
            writeLog(message);
    }
}

#endif // PSP_PLATFORM
