#include "love.h"
#include <iostream>
#include <SDL3/SDL.h>
#include "modules/window/Window.h"

static int love_preload(lua_State *L, lua_CFunction f, const char *name) {
    lua_getglobal(L, "package");
    lua_getfield(L, -1, "preload");
    lua_pushcfunction(L, f);
    lua_setfield(L, -2, name);
    lua_pop(L, 2);
    return 0;
}

enum DoneAction {
    DONE_QUIT,
    DONE_RESTART,
};

static love::Variant restartvalue;
static int retval = 0;

void love_register(lua_State *L) {
    love_preload(L, luaopen_love, "love");
    std::cout << "LÖVE modules preloaded." << std::endl;
}

int love_run(lua_State *L) {
    std::cout << "LÖVE Engine: Initializing SDL..." << std::endl;
    
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS)) {
        std::cerr << "SDL_Init Error: " << SDL_GetError() << std::endl;
        return -1;
    }

    std::cout << "Preloading love..." << std::endl;
    love_preload(L, luaopen_love, "love");

    // Initialize global arg table
    std::cout << "Setting up arg table..." << std::endl;
    lua_newtable(L);
    lua_pushstring(L, "love_rmlui");
    lua_rawseti(L, -2, 0);
    lua_pushstring(L, "./assets");
    lua_rawseti(L, -2, 1);
    lua_setglobal(L, "arg");

    std::cout << "Requiring love..." << std::endl;
    lua_getglobal(L, "require");
    lua_pushstring(L, "love");
    lua_call(L, 1, 1);
    lua_pushvalue(L, -1);
    lua_setglobal(L, "love");

    // Force OpenGL renderer only
    std::cout << "Setting OpenGL as the only renderer..." << std::endl;
    lua_getglobal(L, "love");
    lua_getfield(L, -1, "_setRenderers");
    lua_createtable(L, 1, 0);
    lua_pushstring(L, "opengl");
    lua_rawseti(L, -2, 1);
    lua_call(L, 1, 0);
    lua_pop(L, 1);

    // Add love._exe = true and love.restart
    lua_getglobal(L, "love");
    lua_pushboolean(L, 1);
    lua_setfield(L, -2, "_exe");
    love::luax_pushvariant(L, restartvalue);
    lua_setfield(L, -2, "restart");
    restartvalue = love::Variant();
    lua_pop(L, 1);

    // Require love.boot
    std::cout << "Requiring love.boot..." << std::endl;
    lua_getglobal(L, "require");
    lua_pushstring(L, "love.boot");
    lua_call(L, 1, 1);
    if (!lua_isfunction(L, -1)) {
        std::cerr << "Error: love.boot is not a function!" << std::endl;
        return -1;
    }

    // Store boot function in registry
    lua_pushinteger(L, 0xDEADBEEF);
    lua_pushvalue(L, -2);
    lua_settable(L, LUA_REGISTRYINDEX);
    lua_pop(L, 1);

    // Create a new thread for the boot coroutine
    lua_State *thread = lua_newthread(L);

    // Push boot function onto thread
    lua_pushinteger(thread, 0xDEADBEEF);
    lua_gettable(thread, LUA_REGISTRYINDEX);

    int nres;
    bool booted = false;

    std::cout << "Starting LÖVE boot process..." << std::endl;

    while (true) {
        int res = love::luax_resume(thread, 0, &nres);

        if (res == LUA_YIELD) {
            if (!booted) {
                // First yield = earlyinit completed (love.boot + love.init + love.run done)
                booted = true;
                std::cout << "LÖVE initialization complete, window created." << std::endl;

                // Access the SDL window and GL context LÖVE created
                auto *w = love::Module::getInstance<love::window::Window>(love::Module::M_WINDOW);
                if (w) {
                    SDL_Window *sdlWindow = (SDL_Window *)w->getHandle();
                    SDL_GLContext glContext = SDL_GL_GetCurrentContext();
                    std::cout << "Got LÖVE SDL window: " << sdlWindow
                              << ", GL context: " << glContext << std::endl;
                }
            }
        } else if (res == 0) {
            std::cout << "LÖVE application exited normally." << std::endl;
            break;
        } else {
            const char *err = lua_tostring(thread, -1);
            std::cerr << "LÖVE boot coroutine crashed: " << (err ? err : "unknown error") << std::endl;
            break;
        }
    }

    return 0;
}
