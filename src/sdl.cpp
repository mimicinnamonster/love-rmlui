#include "sdl.h"
#include "rmlui.h"
#include "hotreload.h"

#include <chrono>
#include <iostream>
#include <thread>

#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>

// Internal state
SDL_Window *g_window = nullptr;
SDL_GLContext g_love_gl_context = nullptr;
SDL_GLContext g_rmlui_gl_context = nullptr;
SDL_GLContext g_previous_gl_context = nullptr;

bool g_hot_restart_pending = false;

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

// ── RmlUi overlay render ───────────────────────────────────────────────────

void sdl_render_rmlui_frame(float dt) {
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

    RmlUi::Get().UpdateMousePosition();
    RmlUi::Get().Update(dt);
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

// ── Standalone RmlUi render loop (no LOVE) ───────────────────────────────
//
// Used when love:run() is not called.  Drives the window with RmlUi only:
// processes SDL events, renders RmlUi on its GL context, swaps buffers,
// and watches for file changes to signal hot restart.
// ───────────────────────────────────────────────────────────────────────────

void sdl_rmlui_standalone_loop() {
  auto last_time = std::chrono::steady_clock::now();

  while (true) {
    // ── Process SDL events ─────────────────────────────────
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      Rml::Context *ctx = RmlUi::Get().GetContext();
      switch (event.type) {
      case SDL_EVENT_QUIT:
      case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        return;
      case SDL_EVENT_MOUSE_MOTION:
        if (ctx)
          ctx->ProcessMouseMove(event.motion.x, event.motion.y, 0);
        break;
      case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (ctx)
          ctx->ProcessMouseButtonDown(event.button.button - 1, 0);
        break;
      case SDL_EVENT_MOUSE_BUTTON_UP:
        if (ctx)
          ctx->ProcessMouseButtonUp(event.button.button - 1, 0);
        break;
      case SDL_EVENT_KEY_DOWN:
        if (event.key.key == SDLK_ESCAPE) return;
        if (ctx) {
          Rml::Input::KeyIdentifier rmlui_key =
              (Rml::Input::KeyIdentifier)event.key.key;
          ctx->ProcessKeyDown(rmlui_key, 0);
        }
        break;
      case SDL_EVENT_KEY_UP:
        if (ctx) {
          Rml::Input::KeyIdentifier rmlui_key =
              (Rml::Input::KeyIdentifier)event.key.key;
          ctx->ProcessKeyUp(rmlui_key, 0);
        }
        break;
      case SDL_EVENT_TEXT_INPUT:
        if (ctx)
          ctx->ProcessTextInput(event.text.text);
        break;
      default:
        break;
      }
    }

    // ── Frame timing ────────────────────────────────────────
    auto now = std::chrono::steady_clock::now();
    float dt = std::chrono::duration<float>(now - last_time).count();
    last_time = now;

    // ── Render RmlUi on its own GL context ──────────────────
    SDL_GL_MakeCurrent(g_window, g_rmlui_gl_context);
    glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    RmlUi::Get().UpdateMousePosition();
    RmlUi::Get().Update(dt);
    RmlUi::Get().Render();
    SDL_GL_SwapWindow(g_window);

    // ── Hot restart via file watcher ────────────────────────
    {
      std::string changed;
      while (g_file_watcher.poll(changed)) {
        std::cout << "\xF0\x9F\x94\x84 " << changed
                  << " — restarting (standalone)\n";
        g_hot_restart_pending = true;
        return;
      }
    }

    // ── Frame cap ───────────────────────────────────────────
    auto frame_end = std::chrono::steady_clock::now();
    double elapsed_ms = std::chrono::duration<double, std::milli>(
        frame_end - now).count();
    constexpr double TARGET_MS = 1000.0 / 60.0;
    if (elapsed_ms < TARGET_MS) {
      std::this_thread::sleep_for(
          std::chrono::duration<double, std::milli>(TARGET_MS - elapsed_ms));
    }
  }
}
