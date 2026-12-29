#ifdef PSP_PLATFORM

#include <exception>
#include "client/Minecraft.h"
#include "platform/Log.h"
#include "psp/system/PspBootstrap.h"
#include "java/String.h"

int main(int argc, char* argv[])
{
    (void)argc;
    (void)argv;

    if (!McLog::openSessionFile("ms0:/PSP/GAME/OptiCraft"))
        MC_LOG_WARN("psp", "Could not open debug.log in the game directory\n");

    PspBootstrap::init();

    MC_LOG_INFO("psp", "Starting Minecraft\n");
    try
    {
        jstring username = "PspPlayer";
        jstring auth = "-";
        Minecraft::start(&username, &auth);
    }
    catch (const std::exception& e)
    {
        MC_LOG_ERROR("psp", "Uncaught exception: %s\n", e.what());
    }

    MC_LOG_INFO("psp", "Minecraft returned; shutting down\n");
    McLog::flush();
    PspBootstrap::shutdown();
    return 0;
}

#endif // PSP_PLATFORM
