#include "sdl.h"
#include "rmlui.h"

#include <chrono>
#include <iostream>

#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>

// Internal state
SDL_Window *g_window = nullptr;
SDL_GLContext g_love_gl_context = nullptr;
SDL_GLContext g_rmlui_gl_context = nullptr;
SDL_GLContext g_previous_gl_context = nullptr;

// Simple FPS counter
static int g_fps_count = 0;
static auto g_fps_timer = std::chrono::steady_clock::now();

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
  static bool created = false;
  if (created)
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

  created = true;
  std::cout << "SDL window + GL contexts created (" << width << "x" << height
            << ")." << std::endl;
  return g_window;
}

// Context accessors
SDL_GLContext sdl_get_love_context() { return g_love_gl_context; }
SDL_GLContext sdl_get_rmlui_context() { return g_rmlui_gl_context; }
SDL_GLContext sdl_get_previous_context() { return g_previous_gl_context; }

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

// Cleanup
void sdl_destroy_window() {
  if (g_rmlui_gl_context) {
    SDL_GL_DestroyContext(g_rmlui_gl_context);
    g_rmlui_gl_context = nullptr;
  }
  if (g_love_gl_context) {
    SDL_GL_DestroyContext(g_love_gl_context);
    g_love_gl_context = nullptr;
  }
  if (g_window) {
    SDL_DestroyWindow(g_window);
    g_window = nullptr;
  }
}

// ── RmlUi overlay render ───────────────────────────────────────────────────

void sdl_render_rmlui_frame() {
  if (!g_window || !g_rmlui_gl_context)
    return;

  try {
    glFlush();

    // GPU-only framebuffer capture
    {
      int w = 0, h = 0;
      SDL_GetWindowSize(g_window, &w, &h);
      if (w > 0 && h > 0) {
        static GLuint capture_tex = 0;
        if (!capture_tex) {
          glGenTextures(1, &capture_tex);
          glBindTexture(GL_TEXTURE_2D, capture_tex);
          glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA,
                       GL_UNSIGNED_BYTE, nullptr);
          glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
          glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
          glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
          glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
          glBindTexture(GL_TEXTURE_2D, 0);
        }

        glBindTexture(GL_TEXTURE_2D, capture_tex);
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
        glBindTexture(GL_TEXTURE_2D, 0);
        (void)glGetError();

        RmlUi::Get().SetBackgroundTexture(capture_tex, w, h);
      }
    }

    // Switch to RmlUi's context
    SDL_GL_MakeCurrent(g_window, g_rmlui_gl_context);

    RmlUi::Get().Update(0.016f);
    RmlUi::Get().Render();

    glFlush();

    SDL_GL_MakeCurrent(g_window, g_love_gl_context);

  } catch (const std::exception &e) {
    std::cerr << "Exception in sdl_render_rmlui_frame: " << e.what()
              << std::endl;
  } catch (...) {
    std::cerr << "Exception in sdl_render_rmlui_frame" << std::endl;
  }
}
