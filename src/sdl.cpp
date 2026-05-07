#include "sdl.h"
#include "rmlui.h"

#include <iostream>

// glFinish() is needed for proper context-switch synchronization on macOS
// (Metal translation layer). It's deprecated on macOS 10.14+ but still
// required here because each GL context maps to an independent Metal
// command queue, and glFinish() is the only portable way to guarantee
// execution order across queues.
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>

// ---------------------------------------------------------------------------
// Internal state: SDL window and the two GL contexts.
// Both contexts are on the same SDL window and share FBO 0 (system backbuffer).
// Each context has its own complete GL state machine, so no state save/restore
// is needed when switching between them.
// ---------------------------------------------------------------------------
static SDL_Window *g_window = nullptr;
static SDL_GLContext g_love_gl_context = nullptr;
static SDL_GLContext g_rmlui_gl_context = nullptr;

bool sdl_init() {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS)) {
        std::cerr << "SDL_Init Error: " << SDL_GetError() << std::endl;
        return false;
    }
    return true;
}

void sdl_setup_window(SDL_Window *window) {
    g_window = window;
    g_love_gl_context = SDL_GL_GetCurrentContext();
    g_rmlui_gl_context = SDL_GL_CreateContext(g_window);
}

void sdl_make_rmlui_context_current() {
    SDL_GL_MakeCurrent(g_window, g_rmlui_gl_context);
}

void sdl_make_love_context_current() {
    SDL_GL_MakeCurrent(g_window, g_love_gl_context);
}

void sdl_render_rmlui_frame() {
    // Guard: RmlUi context may not be created yet (e.g. present hook called
    // before love.window.setMode has completed).
    if (!g_window || !g_rmlui_gl_context) return;

    try {
        // Ensure all of LÖVE's rendering commands (flushBatchedDraws) have
        // completed on the GPU before RmlUi starts rendering on top.
        glFinish();

        // Switch to RmlUi's context
        SDL_GL_MakeCurrent(g_window, g_rmlui_gl_context);

        RmlUi::Get().Update(0.016f);
        RmlUi::Get().Render();

        // Ensure RmlUi's overlay rendering is complete before we present
        // (the swap happens in LÖVE's context, another Metal queue).
        glFinish();

        // Switch back to LÖVE's context for the swap
        SDL_GL_MakeCurrent(g_window, g_love_gl_context);
    } catch (const std::exception &e) {
        std::cerr << "Exception in sdl::render_rmlui_frame: " << e.what() << std::endl;
    } catch (...) {
        std::cerr << "Exception in sdl::render_rmlui_frame" << std::endl;
    }
}