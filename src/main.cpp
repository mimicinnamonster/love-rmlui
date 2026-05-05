#include <lua.hpp>
#include <iostream>
#include <cstring>

#include "love.h"
#include "rmlui.h"

int main(int argc, char **argv) {
    std::cout << "Starting LÖVE + RmlUi Integration..." << std::endl;

    lua_State *L = luaL_newstate();
    luaL_openlibs(L);

    love_register(L);
    // rmlui_register(L);

    love_run(L);

    std::cout << "Application exited." << std::endl;
    lua_close(L);
    return 0;
}