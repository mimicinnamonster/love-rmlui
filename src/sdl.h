#pragma once

#include <SDL3/SDL.h>

// ---------------------------------------------------------------------------
// Lazy window singleton.
//
// sdl_get_window() creates the window + both GL contexts on the first call,
// returns the existing window on every subsequent call.  Pure SDL, no LOVE
// or RmlUi dependencies.
// ---------------------------------------------------------------------------
SDL_Window *sdl_get_window(const char *title, int width, int height, Uint32 flags);

// Context accessors (valid after sdl_get_window() succeeds).
SDL_GLContext sdl_get_love_context();
SDL_GLContext sdl_get_rmlui_context();
SDL_GLContext sdl_get_previous_context();

// Context switching.
void sdl_make_love_context_current();
void sdl_make_rmlui_context_current();

/// Restore whatever GL context was current before the most recent
/// sdl_make_rmlui_context_current() call.  Lets the RmlUi translation unit
/// switch back without knowing about Love's context.
void sdl_restore_previous_context();

/// Full-frame RmlUi overlay render:
///   1. glFinish() — wait for LOVE GPU commands
///   2. SDL_GL_MakeCurrent → RmlUi context
///   3. RmlUi::Update() + RmlUi::Render()
///   4. glFinish() — wait for RmlUi GPU commands
///   5. SDL_GL_MakeCurrent → LOVE context
void sdl_render_rmlui_frame();

/// Initialize SDL subsystems (video, audio, events).
bool sdl_init();

/// Destroy window and both GL contexts.
void sdl_destroy_window();

// ---------------------------------------------------------------------------
// Internal state (visible to love + rmlui translation units).
// ---------------------------------------------------------------------------
extern SDL_Window *g_window;
extern SDL_GLContext g_love_gl_context;
extern SDL_GLContext g_rmlui_gl_context;

/// Saved by sdl_make_rmlui_context_current(), restored by
/// sdl_restore_previous_context().  Visible so other TUs could peek if
/// needed, but normal usage goes through the functions above.
extern SDL_GLContext g_previous_gl_context;
