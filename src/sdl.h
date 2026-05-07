#pragma once

#include <SDL3/SDL.h>

/// Initialize SDL subsystems (video, audio, events).
/// Returns true on success, false on failure.
bool sdl_init();

/// Set up the SDL window and create a separate GL context for RmlUi.
/// Stores the LOVE GL context (current at call time) and creates a new context
/// on the same window for RmlUi's isolated GL state machine.
void sdl_setup_window(SDL_Window *window);

/// Make the RmlUi GL context current on the shared window.
void sdl_make_rmlui_context_current();

/// Make the LÖVE GL context current on the shared window.
void sdl_make_love_context_current();

/// Render the RmlUi overlay:
///   1. glFinish() — ensure all LOVE GPU commands are done
///   2. SDL_GL_MakeCurrent → RmlUi's context
///   3. RmlUi::Update() + RmlUi::Render()
///   4. glFinish() — ensure RmlUi's GPU commands are done
///   5. SDL_GL_MakeCurrent → LOVE's context
void sdl_render_rmlui_frame();