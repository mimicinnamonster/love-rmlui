#include <iostream>
#include <signal.h>
#include <execinfo.h>
#include <unistd.h>

#include "love.h"
#include "rmlui.h"
#include "sdl.h"

void crash_handler(int sig) {
    void *array[32];
    size_t size = backtrace(array, 32);
    fprintf(stderr, "\nSignal %d:\n", sig);
    backtrace_symbols_fd(array, size, STDERR_FILENO);
    _exit(1);
}

int main(int argc, char **argv) {
    signal(SIGSEGV, crash_handler);
    signal(SIGABRT, crash_handler);
    std::cout << "Starting LÖVE + RmlUi Integration..." << std::endl;

    sdl_init();

    lua_State *L = luaL_newstate();
    luaL_openlibs(L);

    // Register preloaders for love and rmlui.
    // They are lazily initialized when Lua calls require "love" / require "rmlui".
    love_init(L);
    rmlui_init(L);

    // Execute main.lua. It should require "love" and "rmlui" manually.
    if (luaL_dofile(L, "assets/main.lua") != LUA_OK) {
        std::cerr << "Error: " << lua_tostring(L, -1) << std::endl;
        lua_pop(L, 1);
    }

    std::cout << "Application exited." << std::endl;
    lua_close(L);
    return 0;
}