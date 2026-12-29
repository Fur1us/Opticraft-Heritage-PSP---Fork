#include "platform/ClientPlatformPolicy.h"

#ifdef PSP_PLATFORM

#include "net/minecraft/src/GameSettings.h"
#include "net/minecraft/src/RenderEngine.h"
#include "platform/Log.h"

namespace ClientPlatformPolicy
{
int initialWidth()
{
    return 480;
}

int initialHeight()
{
    return 272;
}

std::string minecraftDirectory()
{
    return "ms0:/PSP/GAME/OptiCraft";
}

std::vector<std::string> storageRoots()
{
    return {minecraftDirectory(), "ms0:/", "ef0:/"};
}

bool saveConverterUsesSavesSubdirectory()
{
    return false;
}

void applyGameSettingsDefaults(GameSettings* settings)
{
    if (settings == nullptr)
        return;

    // Optimized PSP defaults: Fast graphics, Tiny render distance for 333MHz single core
    settings->renderDistance = 3; // Tiny (minimal chunk radius)
    settings->ambientOcclusion = false;
    settings->ofAnimatedWater = 2;
    settings->ofAnimatedLava = 2;
    settings->ofAnimatedFire = false;
    settings->ofAnimatedPortal = false;
    settings->ofAnimatedRedstone = false;
    settings->ofAnimatedExplosion = false;
    settings->ofAnimatedFlame = true;
    settings->ofAnimatedSmoke = false;
    settings->advancedOpengl = false;
    settings->ofOcclusionFancy = false;
}

void preloadStartupTextures(RenderEngine* renderEngine)
{
    if (renderEngine == nullptr)
        return;

    static const char* const kCommonMobTextures[] = {
        "/mob/sheep.png",
        "/mob/sheep_fur.png",
        "/mob/cow.png",
        "/mob/pig.png",
        "/mob/chicken.png",
        "/mob/zombie.png",
        "/mob/skeleton.png",
        "/mob/creeper.png",
        "/mob/spider.png",
        "/mob/redcow.png",
        "/mob/villager/farmer.png",
    };

    for (const char* tex : kCommonMobTextures)
        renderEngine->getTexture(tex);
}

void releaseWorldEntryAssets(RenderEngine* renderEngine)
{
    if (renderEngine == nullptr)
        return;

    for (int face = 0; face < 6; ++face)
        renderEngine->releaseTexture(
            "/title/bg/panorama" + std::to_string(face) + ".png");
    renderEngine->releaseTexture("/legacy/panorama.png");
    renderEngine->releaseTexture("/legacy/panorama-night.png");
    renderEngine->releaseTexture("/title/mclogo.png");
    renderEngine->clearDecodedTextureCache();
}

int panoramaSampleGrid()
{
    return 8;
}

void shutdownFlush()
{
    // Nothing to drain on the PSP: the teardown returns through main_psp.cpp.
}

void shutdownFinalize()
{
    // PLATFORM_EXIT_PROCESS_ON_SHUTDOWN is 0 here, so the shutdown returns
    // to main_psp.cpp instead of exiting -- this only exists to keep the
    // one-policy-symbol-per-platform contract.
}

void reportCrash(const std::string& description)
{
    MC_LOG_ERROR("crash", "[PSP Crash] %s\n", description.c_str());
}

} // namespace ClientPlatformPolicy

#endif // PSP_PLATFORM
