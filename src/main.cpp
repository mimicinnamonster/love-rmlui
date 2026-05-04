#include <lua.hpp>
#include <iostream>
#include <cstring>

#include "love.h"
#include "rmlui.h"

// Global reference to RmlUi for Lua access
RmlUi* g_rmlui = nullptr;

// The game script that integrates LÖVE and RmlUi
static const char game_script[] = R"(
print("hi")
local love = require("love")
print("love", love)
require("rmlui")
print("rmlui", rmlui)

-- Force OpenGL renderer before loading graphics
-- love._setRenderers({"opengl"})
)";

int main(int argc, char **argv) {
    std::cout << "Starting LÖVE + RmlUi Integration..." << std::endl;

    // 1. Create Lua state
    lua_State *L = luaL_newstate();
    luaL_openlibs(L);

    // 2. Register LÖVE modules in preload (don't call them yet)
    love_register(L);

    // 3. Register our RmlUi module
    rmlui_register(L);

    // 4. Run our game script to set up love framework and callbacks
    std::cout << "Running game script..." << std::endl;
    if (luaL_dostring(L, game_script) != 0) {
        std::cerr << "Error running game script: " << lua_tostring(L, -1) << std::endl;
        return 1;
    }
    
    // 5. Check if love.run is set up and all love.run() which handles the main loop
    // love_run(L);

    std::cout << "Application exited." << std::endl;
    lua_close(L);
    return 0;
}