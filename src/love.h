#pragma once

#include "modules/love/love.h"
#include "common/config.h"
#include "common/Variant.h"
#include "common/runtime.h"

#include <SDL3/SDL.h>
#include "modules/window/Window.h"

extern "C" {
    #include <lua.h>
    #include <lualib.h>
    #include <lauxlib.h>
}

#include "rmlui.h"

void love_register(lua_State *L);
int love_run(lua_State *L);