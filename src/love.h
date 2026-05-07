#pragma once

extern "C" {
    #include <lua.h>
    #include <lualib.h>
    #include <lauxlib.h>
}

/// Register the "love" module preloader (package.preload["love"]).
/// The actual LÖVE C++ modules are initialized when Lua calls require "love".
void love_init(lua_State *L);
