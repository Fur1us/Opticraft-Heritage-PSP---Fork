#include "lwjgl/Display.h"
#include "lwjgl/Mouse.h"
#include "lwjgl/Keyboard.h"

#ifdef PSP_PLATFORM

#include <SDL.h>
#include "psp/system/PspBootstrap.h"
#include "psp/input/PspPadState.h"
#include "client/Minecraft.h"
#include "net/minecraft/src/GuiScreen.h"
#include "platform/Log.h"

#include <stdexcept>
#include <string>

namespace
{
    SDL_Window* s_window = nullptr;
    SDL_GLContext s_glContext = nullptr;
    bool s_created = false;
}

namespace lwjgl
{
namespace Display
{

void setDisplayMode(const DisplayMode &) {}

DisplayMode getDisplayMode()
{
    return DisplayMode(480, 272);
}

void setTitle(const jstring &) {}
void setFullscreen(bool) {}

bool isCloseRequested()
{
    return !PspBootstrap::isRunning();
}

bool isVisible() { return true; }
bool isActive()  { return true; }

void create()
{
    if (s_created) return;

    MC_LOG_INFO("psp.display", "SDL_Init begin\n");
    if (SDL_Init(SDL_INIT_VIDEO) != 0)
        throw std::runtime_error(std::string("SDL_Init failed: ") + SDL_GetError());
    MC_LOG_INFO("psp.display", "SDL_Init ready\n");

    MC_LOG_INFO("psp.display", "SDL_CreateWindow begin\n");
    s_window = SDL_CreateWindow("OptiCraft Heritage", 0, 0, 480, 272, SDL_WINDOW_SHOWN | SDL_WINDOW_OPENGL);
    if (!s_window)
    {
        const std::string error = SDL_GetError();
        SDL_Quit();
        throw std::runtime_error("SDL_CreateWindow failed: " + error);
    }
    MC_LOG_INFO("psp.display", "SDL_CreateWindow ready\n");

    MC_LOG_INFO("psp.display", "SDL_GL_CreateContext begin\n");
    s_glContext = SDL_GL_CreateContext(s_window);
    if (!s_glContext)
    {
        const std::string error = SDL_GetError();
        SDL_DestroyWindow(s_window);
        s_window = nullptr;
        SDL_Quit();
        throw std::runtime_error("SDL_GL_CreateContext failed: " + error);
    }
    MC_LOG_INFO("psp.display", "SDL_GL_CreateContext ready\n");

    MC_LOG_INFO("psp.display", "SDL_GL_MakeCurrent begin\n");
    if (SDL_GL_MakeCurrent(s_window, s_glContext) != 0)
    {
        const std::string error = SDL_GetError();
        SDL_GL_DeleteContext(s_glContext);
        s_glContext = nullptr;
        SDL_DestroyWindow(s_window);
        s_window = nullptr;
        SDL_Quit();
        throw std::runtime_error("SDL_GL_MakeCurrent failed: " + error);
    }
    MC_LOG_INFO("psp.display", "SDL_GL_MakeCurrent ready\n");

    PspPadState::init();
    s_created = true;
}

void swapBuffers()
{
    if (s_window)
        SDL_GL_SwapWindow(s_window);
}

void processMessages()
{
    PspPadState::update();

    SDL_Event ev;
    while (SDL_PollEvent(&ev))
    {
        if (ev.type == SDL_QUIT)
            PspBootstrap::requestExit();
    }
}

void update(bool doProcessMessages)
{
    swapBuffers();
    if (doProcessMessages)
        processMessages();
}

int_t getX() { return 0; }
int_t getY() { return 0; }
int_t getWidth()  { return 480; }
int_t getHeight() { return 272; }

} // namespace Display
} // namespace lwjgl

#endif // PSP_PLATFORM
