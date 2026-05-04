#include "love.h"
#include <iostream>

void love_register(lua_State *L) {
    lua_getglobal(L, "package");
    lua_getfield(L, -1, "preload");
    
    lua_pushcfunction(L, luaopen_love);
    lua_setfield(L, -2, "love");
    
    lua_pushcfunction(L, luaopen_love_nogame);
    lua_setfield(L, -2, "love.nogame");
    
    lua_pushcfunction(L, luaopen_love_arg);
    lua_setfield(L, -2, "love.arg");
    
    lua_pushcfunction(L, luaopen_love_window);
    lua_setfield(L, -2, "love.window");
    
    lua_pushcfunction(L, luaopen_love_graphics);
    lua_setfield(L, -2, "love.graphics");
    
    lua_pushcfunction(L, luaopen_love_timer);
    lua_setfield(L, -2, "love.timer");
    
    lua_pushcfunction(L, luaopen_love_event);
    lua_setfield(L, -2, "love.event");
    
    lua_pushcfunction(L, luaopen_love_keyboard);
    lua_setfield(L, -2, "love.keyboard");
    
    lua_pushcfunction(L, luaopen_love_mouse);
    lua_setfield(L, -2, "love.mouse");
    
    lua_pushcfunction(L, luaopen_love_callbacks);
    lua_setfield(L, -2, "love.callbacks");
    
    lua_pushcfunction(L, luaopen_love_font);
    lua_setfield(L, -2, "love.font");
    
    lua_pop(L, 2);  // pop preload
    std::cout << "LÖVE modules preloaded." << std::endl;
}

int love_run(lua_State *L) {
   lua_getglobal(L, "love");
    lua_getfield(L, -1, "run");
    std::cout << "love.run exists: " << (lua_isfunction(L, -1) ? "yes" : "no") << std::endl;
    lua_pop(L, 2);

    std::cout << "Game script loaded. Running LÖVE main loop..." << std::endl;

    lua_getglobal(L, "love");
    lua_getfield(L, -1, "run");
    if (lua_isnil(L, -1)) {
        std::cerr << "ERROR: love.run is nil!" << std::endl;
        return 1;
    }
    if (lua_pcall(L, 0, 0, 0) != 0) {
        // love.run() only returns on quit
        std::cerr << "Error in love.run: " << lua_tostring(L, -1) << std::endl;
        return 1;
    }

    return 0;
}

