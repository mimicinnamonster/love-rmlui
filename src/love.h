#pragma once

#include "modules/love/love.h"
#include "common/config.h"

extern "C" {
    #include <lua.h>
    #include <lualib.h>
    #include <lauxlib.h>
}

// LÖVE module declarations
extern "C" {
    int luaopen_rmlui(lua_State *L);
    
    // LÖVE modules (these are already defined in liblove)
    extern int luaopen_love_window(lua_State*);
    extern int luaopen_love_graphics(lua_State*);
    extern int luaopen_love_timer(lua_State*);
    extern int luaopen_love_event(lua_State*);
    extern int luaopen_love_keyboard(lua_State*);
    extern int luaopen_love_mouse(lua_State*);
    extern int luaopen_love_callbacks(lua_State*);
    extern int luaopen_love_font(lua_State*);
}

void love_register(lua_State *L);
int love_run(lua_State *L);