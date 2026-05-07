#pragma once

extern "C" {
    #include <lua.h>
    #include <lauxlib.h>
}

// Lua 5.4 compatibility: provides lua_cpcall (removed in Lua 5.2) for LÖVE.
// Must wrap Lua includes in extern "C" so LÖVE's own extern "C" includes
// don't get blocked by include guards with wrong linkage.
// Must be static inline (not a declaration + lua.cpp) because this header is
// force-included into LÖVE's compilation units via -include, and LÖVE's
// static libraries are linked into libliblove.a.dylib before our lua.cpp
// is ever compiled. Each TU gets its own copy at compile time.
static inline int lua_cpcall(lua_State *L, lua_CFunction func, void *ud) {
    lua_pushcfunction(L, func);
    lua_pushlightuserdata(L, ud);
    return lua_pcall(L, 1, 0, 0);
}