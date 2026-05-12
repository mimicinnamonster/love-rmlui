#pragma once

#include <SDL3/SDL.h>

// ---------------------------------------------------------------------------
// Lazy window singleton.
//
// sdl_get_window() creates the window + both GL contexts on the first call,
// returns the existing window on every subsequent call.  Pure SDL, no LOVE
// or RmlUi dependencies.
//
// Two contexts are needed because LOVE and RmlUi operate independently.
// Contexts are shared (SDL_GL_SHARE_WITH_CURRENT_CONTEXT) so texture objects
// created in one context are accessible from the other.
// ---------------------------------------------------------------------------
SDL_Window *sdl_get_window(const char *title, int width, int height,
                           Uint32 flags);

// Context accessors.
SDL_GLContext sdl_get_love_context();
SDL_GLContext sdl_get_rmlui_context();

// Context switching.
void sdl_make_love_context_current();
void sdl_make_rmlui_context_current();
void sdl_restore_previous_context();

/// Returns true if there are any pending SDL events in the queue (without
/// consuming them).  Used by the idle-detection logic to wake on input.
bool sdl_has_pending_events();

/// Block until either a new SDL event arrives or timeout_ms elapses.
/// Returns true if an event was available (i.e. wake-up is needed).
/// Does NOT consume the event — love.event.pump() in the Lua closure will.
bool sdl_wait_for_event_timeout(int timeout_ms);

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
