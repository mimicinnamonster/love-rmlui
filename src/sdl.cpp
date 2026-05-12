#include "sdl.h"

#include <chrono>
#include <iostream>
#include <thread>

// Internal state
SDL_Window *g_window = nullptr;
SDL_GLContext g_love_gl_context = nullptr;
SDL_GLContext g_rmlui_gl_context = nullptr;
SDL_GLContext g_previous_gl_context = nullptr;

// SDL subsystem init
bool sdl_init() {
  if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS)) {
    std::cerr << "SDL_Init Error: " << SDL_GetError() << std::endl;
    return false;
  }
  return true;
}

// Lazy window singleton
SDL_Window *sdl_get_window(const char *title, int width, int height,
                           Uint32 flags) {
  if (g_window)
    return g_window;

  // Match LOVE's GL framebuffer attribute setup
  SDL_GL_SetAttribute(SDL_GL_RED_SIZE, 8);
  SDL_GL_SetAttribute(SDL_GL_GREEN_SIZE, 8);
  SDL_GL_SetAttribute(SDL_GL_BLUE_SIZE, 8);
  SDL_GL_SetAttribute(SDL_GL_ALPHA_SIZE, 8);
  SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
  SDL_GL_SetAttribute(SDL_GL_RETAINED_BACKING, 0);
  SDL_GL_SetAttribute(SDL_GL_DEPTH_SIZE, 24);
  SDL_GL_SetAttribute(SDL_GL_STENCIL_SIZE, 8);
  SDL_GL_SetAttribute(SDL_GL_MULTISAMPLEBUFFERS, 0);
  SDL_GL_SetAttribute(SDL_GL_MULTISAMPLESAMPLES, 0);

  // OpenGL 3.3 core profile
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
  SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);

  g_window = SDL_CreateWindow(title, width, height, flags | SDL_WINDOW_OPENGL);
  if (!g_window) {
    std::cerr << "SDL_CreateWindow Error: " << SDL_GetError() << std::endl;
    return nullptr;
  }

  g_love_gl_context = SDL_GL_CreateContext(g_window);
  if (!g_love_gl_context) {
    std::cerr << "SDL_GL_CreateContext (love) Error: " << SDL_GetError()
              << std::endl;
    SDL_DestroyWindow(g_window);
    g_window = nullptr;
    return nullptr;
  }

  // Make LOVE context current so the shared context can access textures
  SDL_GL_MakeCurrent(g_window, g_love_gl_context);

  // Set share attribute before creating RmlUi context
  SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);

  g_rmlui_gl_context = SDL_GL_CreateContext(g_window);
  if (!g_rmlui_gl_context) {
    std::cerr << "SDL_GL_CreateContext (rmlui) Error: " << SDL_GetError()
              << std::endl;
    SDL_GL_DestroyContext(g_love_gl_context);
    SDL_DestroyWindow(g_window);
    g_window = nullptr;
    g_love_gl_context = nullptr;
    return nullptr;
  }

  std::cout << "SDL window + GL contexts created (" << width << "x" << height
            << ")." << std::endl;
  return g_window;
}

// Context accessors
SDL_GLContext sdl_get_love_context() { return g_love_gl_context; }
SDL_GLContext sdl_get_rmlui_context() { return g_rmlui_gl_context; }

// Context switching
void sdl_make_love_context_current() {
  SDL_GL_MakeCurrent(g_window, g_love_gl_context);
}

void sdl_make_rmlui_context_current() {
  g_previous_gl_context = SDL_GL_GetCurrentContext();
  SDL_GL_MakeCurrent(g_window, g_rmlui_gl_context);
}

void sdl_restore_previous_context() {
  SDL_GL_MakeCurrent(g_window, g_previous_gl_context);
  g_previous_gl_context = nullptr;
}

// Cleanup — on macOS we skip GL context destruction because Cocoa's
// NSOpenGLContext crashes with NSConcretePointerArray when contexts
// are destroyed at exit (SDL's atexit handler also tries to clean up,
// causing a double-free).  The OS reclaims GPU resources on exit.
void sdl_destroy_window() {
  if (g_window) {
    SDL_HideWindow(g_window);
    SDL_DestroyWindow(g_window);
    g_window = nullptr;
  }
  g_rmlui_gl_context = nullptr;
  g_love_gl_context = nullptr;
}

// ── Event checking helpers (idle detection) ────────────────────────────────

bool sdl_has_pending_events() {
  if (!g_window) return false;
  return SDL_HasEvents(SDL_EVENT_FIRST, SDL_EVENT_LAST);
}

bool sdl_wait_for_event_timeout(int timeout_ms) {
  if (!g_window) {
    std::this_thread::sleep_for(std::chrono::milliseconds(timeout_ms));
    return false;
  }
  return SDL_WaitEventTimeout(nullptr, timeout_ms);
}
