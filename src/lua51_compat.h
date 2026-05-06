// Lua 5.4 compatibility: provides lua_cpcall (removed in Lua 5.2) for LÖVE.
// Must wrap Lua includes in extern "C" so LÖVE's own extern "C" includes
// don't get blocked by include guards with wrong linkage.
#ifndef LUA51_COMPAT_H
#define LUA51_COMPAT_H

#ifdef __cplusplus
extern "C" {
#endif

#include <lua.h>
#include <lauxlib.h>

#ifdef __cplusplus
}
#endif

static int lua_cpcall(lua_State *L, lua_CFunction func, void *ud) {
    lua_pushcfunction(L, func);
    lua_pushlightuserdata(L, ud);
    return lua_pcall(L, 1, 0, 0);
}

#endif
