#include "love.h"
#include "sdl.h"

#include <common/Variant.h>
#include <common/runtime.h>
#include <modules/graphics/Graphics.h>
#include <modules/window/Window.h>
#include <modules/love/love.h>

#include <iostream>

// Forward declaration for love:run_loop() C function.
static int l_love_run_loop(lua_State *L);

// ---------------------------------------------------------------------------
// Wrapper preloader for require "love"
// ---------------------------------------------------------------------------
static int l_love_require(lua_State *L) {
    luaopen_love(L);

    lua_pushboolean(L, 1);
    lua_setfield(L, -2, "_exe");

    lua_getfield(L, -1, "_setRenderers");
    lua_createtable(L, 1, 0);
    lua_pushstring(L, "opengl");
    lua_rawseti(L, -2, 1);
    lua_call(L, 1, 0);

    static love::Variant restartvalue;
    love::luax_pushvariant(L, restartvalue);
    lua_setfield(L, -2, "restart");
    restartvalue = love::Variant();

    lua_pushcfunction(L, l_love_run_loop);
    lua_setfield(L, -2, "run_loop");

    lua_pushvalue(L, -1);
    lua_setglobal(L, "love");

    std::cout << "LOVE C++ modules pre-loaded (via require \"love\")." << std::endl;
    return 1;
}

void love_init(lua_State *L) {
    lua_getglobal(L, "package");
    lua_getfield(L, -1, "preload");
    lua_pushcfunction(L, l_love_require);
    lua_setfield(L, -2, "love");
    lua_pop(L, 2);
    std::cout << "LOVE preloader registered." << std::endl;
}

// ---------------------------------------------------------------------------
// love:run_loop()
// ---------------------------------------------------------------------------
static int l_love_run_loop(lua_State *L) {
    std::cout << "LOVE: Starting boot + event loop..." << std::endl;

    // ---- 1. arg table ----
    lua_newtable(L);
    lua_pushstring(L, "love_rmlui");
    lua_rawseti(L, -2, 0);
    lua_pushstring(L, "./assets");
    lua_rawseti(L, -2, 1);
    lua_setglobal(L, "arg");

    // ---- 2. cache "main" to prevent reload ----
    lua_getglobal(L, "package");
    lua_getfield(L, -1, "loaded");
    lua_pushstring(L, "main");
    lua_pushboolean(L, 1);
    lua_settable(L, -3);
    lua_pop(L, 2);

    // ---- 3. require love.boot ----
    lua_getglobal(L, "require");
    lua_pushstring(L, "love.boot");
    lua_call(L, 1, 1);
    lua_pop(L, 1);

    // ---- 4. love.boot() ----
    lua_getglobal(L, "love");
    lua_getfield(L, -1, "boot");
    if (lua_pcall(L, 0, 0, 0) != LUA_OK) {
        std::cerr << "love.boot() error: " << lua_tostring(L, -1) << std::endl;
        lua_pop(L, 2);
        return 0;
    }

    // ---- 5. love.init() ----
    lua_getfield(L, -1, "init");
    if (lua_pcall(L, 0, 0, 0) != LUA_OK) {
        std::cerr << "love.init() error: " << lua_tostring(L, -1) << std::endl;
        lua_pop(L, 2);
        return 0;
    }
    lua_pop(L, 1);

    std::cout << "LOVE: Initialisation complete, window created." << std::endl;

    // ---- 6. rmlui_init() ----
    lua_getglobal(L, "rmlui_init");
    if (lua_isfunction(L, -1)) {
        if (lua_pcall(L, 0, 0, 0) != LUA_OK) {
            std::cerr << "rmlui_init error: " << lua_tostring(L, -1) << std::endl;
            lua_pop(L, 1);
        }
    } else {
        lua_pop(L, 1);
    }
    std::cout << "RmlUi panel ready." << std::endl;

    // ---- 7. Call love.run() from Lua to get the event loop ----
    // Call love.run() via Lua code so we get proper Lua semantics.
    luaL_loadstring(L, R"lua(
        -- love.load is the user-defined game loader (set up by example-browser).
        -- Call it now, then return the event loop function.
        if love.load then
            love.load(love.parsedGameArguments, love.rawGameArguments)
        end
        if love.timer then
            love.timer.step()
        end

        -- Return the event loop closure (same logic as standard love.run).
        return function()
            -- Process events.
            if love.event then
                love.event.pump()
                for name, a, b, c, d, e, f, g, h in love.event.poll() do
                    if name == "quit" then
                        if c or not love.quit or not love.quit() then
                            return a or 0, b
                        end
                    end
                    love.handlers[name](a, b, c, d, e, f, g, h)
                end
            end

            -- Update dt.
            local dt = love.timer and love.timer.step() or 0

            -- Call update and draw.
            if love.update then love.update(dt) end

            if love.graphics and love.graphics.isActive() then
                love.graphics.origin()
                love.graphics.clear(love.graphics.getBackgroundColor())
                if love.draw then love.draw() end
                love.graphics.present()
            end

            if love.timer then love.timer.sleep(0.001) end
        end
    )lua");
    if (lua_pcall(L, 0, 1, 0) != LUA_OK) {
        std::cerr << "love.run (emulated) error: " << lua_tostring(L, -1) << std::endl;
        lua_pop(L, 1);
        return 0;
    }

    if (!lua_isfunction(L, -1)) {
        std::cerr << "Event loop factory did not return a function!" << std::endl;
        lua_pop(L, 1);
        return 0;
    }

    // ---- 8. Event loop ----
    std::cout << "LOVE: Entering event loop." << std::endl;
    while (true) {
        lua_pushvalue(L, -1);
        if (lua_pcall(L, 0, 2, 0) != LUA_OK) {
            std::cerr << "Event loop error: " << lua_tostring(L, -1) << std::endl;
            lua_pop(L, 1);
            break;
        }

        if (!lua_isnil(L, -2)) {
            lua_pop(L, 2);
            break;
        }
        lua_pop(L, 2);
    }

    lua_pop(L, 1);
    std::cout << "LOVE: Event loop exited." << std::endl;
    return 0;
}
