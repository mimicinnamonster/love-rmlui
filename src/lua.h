#pragma once

extern "C" {
#include <lauxlib.h>
#include <lua.h>
}

// Lua 5.4 compatibility: provides lua_cpcall (removed in Lua 5.2) for LÖVE.
// Must wrap Lua includes in extern "C" so LÖVE's own extern "C" includes
// don't get blocked by include guards with wrong linkage.
// Must be static inline (not a declaration + lua.cpp) because this header is
// force-included into every LÖVE translation unit via -include.
// Each TU gets its own copy, which works correctly regardless of whether
// LÖVE and Lua are linked statically or dynamically.
static inline int lua_cpcall(lua_State *L, lua_CFunction func, void *ud) {
  lua_pushcfunction(L, func);
  lua_pushlightuserdata(L, ud);
  return lua_pcall(L, 1, 0, 0);
}
