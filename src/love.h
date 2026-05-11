#pragma once

extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
}

/// Register the "love" module preloader (package.preload["love"]).
void love_init(lua_State *L);

/// Inject the lazily-created SDL window (from sdl_get_window) into LOVE's
/// internal sdl::Window module.  After this call, all 57 of LOVE's Window
/// methods work on our window.
///
/// Uses the #define-private-public trick internally — confined to love.cpp.
/// Must be called after sdl_get_window() succeeds.
void love_adopt_window();

/// Initialise LOVE's OpenGL renderer on our context.
/// Calls graphics->setMode() — must be called after love_adopt_window()
/// and with LOVE's GL context made current.
void love_init_graphics(int width, int height);

/// Register Lua-accessible C functions for window adoption
/// (_love_adopt_window, _love_init_graphics).  Called from the
/// "love" preloader so they're available when setMode is intercepted.
void love_register_lua_functions(lua_State *L);

/// Detach our SDL window from LOVE's window module so Lua GC doesn't
/// destroy it during lua_close().  Call before lua_close on restart.
void love_detach_window();
