// WARNING: THIS IS A HUGE HACK WITH UB
// if you haeve problem with setting up a window for some platform this could
// be the reason. The #define-private-public trick is confined to this
// translation unit. We temporarily make all of LOVE's sdl::Window members
// public so we can inject our own SDL window handle — necessary because LOVE
// exposes no public setter for its internal window/glcontext fields.
#define private public
#include <modules/window/sdl/Window.h>
#undef private

#include "love.h"
#include "sdl.h"

#include <chrono>
#include <common/Variant.h>
#include <common/runtime.h>
#include <iostream>
#include <modules/graphics/Graphics.h>
#include <modules/love/love.h>
#include <modules/window/Window.h>
#include <pthread.h>
#include <thread>

// Forward declaration for love:start() C function.
static int l_love_run(lua_State *L);

static int l_love_require(lua_State *L) {
  luaopen_love(L);

  // pretend we are standalone love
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

  lua_pushcfunction(L, l_love_run);
  lua_setfield(L, -2, "run");

  lua_pushvalue(L, -1);
  lua_setglobal(L, "love");

  // Register Lua-accessible functions for window adoption.
  love_register_lua_functions(L);

  std::cout << "LOVE C++ modules pre-loaded (via require \"love\")."
            << std::endl;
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

void love_adopt_window() {
  auto *wnd = static_cast<love::window::sdl::Window *>(
      love::Module::getInstance<love::window::Window>(love::Module::M_WINDOW));

  if (!wnd) {
    std::cerr << "love_adopt_window: M_WINDOW not available." << std::endl;
    return;
  }

  // Close LOVE's (non-existent) window — safe no-op when window == nullptr.
  wnd->close();

  wnd->window = g_window;
  wnd->glcontext = g_love_gl_context;
  wnd->open = true;

  int w = 800, h = 600;
  SDL_GetWindowSize(g_window, &w, &h);
  wnd->windowWidth = w;
  wnd->windowHeight = h;

  int pw = 0, ph = 0;
  SDL_GetWindowSizeInPixels(g_window, &pw, &ph);
  wnd->pixelWidth = pw;
  wnd->pixelHeight = ph;

  std::cout << "LOVE adopted our SDL window (" << w << "x" << h << ")."
            << std::endl;
}

void love_init_graphics(int width, int height) {
  sdl_make_love_context_current();
  auto *gfx = love::Module::getInstance<love::graphics::Graphics>(
      love::Module::M_GRAPHICS);
  if (!gfx) {
    std::cerr << "love_init_graphics: M_GRAPHICS not available." << std::endl;
    return;
  }

  // The context parameter is ignored by LOVE's OpenGL backend — it uses
  // whatever GL context is current when setMode is called.
  gfx->setMode(nullptr, width, height, width, height, true, true, 1);

  std::cout << "LOVE graphics initialised on our context." << std::endl;
}

static int l_love_adopt_window(lua_State *L) {
  (void)L;
  love_adopt_window();
  return 0;
}

static int l_love_init_graphics(lua_State *L) {
  int w = luaL_checkinteger(L, 1);
  int h = luaL_checkinteger(L, 2);
  love_init_graphics(w, h);
  return 0;
}

void love_register_lua_functions(lua_State *L) {
  lua_pushcfunction(L, l_love_adopt_window);
  lua_setglobal(L, "_love_adopt_window");

  lua_pushcfunction(L, l_love_init_graphics);
  lua_setglobal(L, "_love_init_graphics");

  std::cout << "LOVE Lua functions registered (_love_adopt_window, "
               "_love_init_graphics)."
            << std::endl;
}

// ---------------------------------------------------------------------------
// love:run_loop()
// ---------------------------------------------------------------------------
static int l_love_run(lua_State *L) {
  std::cout << "LOVE: Starting boot + event loop..." << std::endl;

  // ---- 1. arg table ----
  lua_newtable(L);
  lua_pushstring(L, "love");
  lua_rawseti(L, -2, 0);
  lua_pushstring(L, "./assets");
  lua_rawseti(L, -2, 1);
  // Force OpenGL-only via command-line args — Metal crashes with our shared-GL-context setup
  lua_pushstring(L, "--excluderenderers");
  lua_rawseti(L, -2, 2);
  lua_pushstring(L, "metal");
  lua_rawseti(L, -2, 3);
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

  std::cout << "LOVE: Initialisation complete." << std::endl;

  // ---- 6. Boot-time Lua initialisation ----
  // Call rmlui_init() to ensure RmlUi is ready, then love.load().
  // Document loading is the user's responsibility in main.lua via
  // rmlui:load(path).
  luaL_loadstring(L, R"lua(
        -- love.load is the user-defined game loader (set by example-browser).
        -- Use rmlui:load(path) inside love.load to load RmlUi documents.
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

        end
    )lua");
  if (lua_pcall(L, 0, 1, 0) != LUA_OK) {
    std::cerr << "Boot Lua error: " << lua_tostring(L, -1) << std::endl;
    lua_pop(L, 1);
    return 0;
  }

  if (!lua_isfunction(L, -1)) {
    std::cerr << "Boot Lua did not return an event-loop function!" << std::endl;
    lua_pop(L, 1);
    return 0;
  }

  // ---- 7. Event loop ----
  std::cout << "LOVE: Entering event loop." << std::endl;

  // Request foreground UI scheduling quality of service.
  // Without this, processes spawned without a TTY (e.g., via agent/daemon)
  // may get reduced timer precision and CPU priority.
  pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);

  // Frame rate cap using sleep_for. macOS Metal ignores SDL_GL_SetSwapInterval
  // and mach_wait_until has a CPU spin-wait, so we enforce timing via sleep.
  constexpr double TARGET_FRAME_MS = 1000.0 / 60.0;
  auto frame_start = std::chrono::steady_clock::now();

  while (true) {
    // Sleep until it's time for the next frame
    auto now = std::chrono::steady_clock::now();
    double elapsed_ms = std::chrono::duration<double, std::milli>(
        now - frame_start).count();
    double remaining_ms = TARGET_FRAME_MS - elapsed_ms;
    if (remaining_ms > 0.5) {
      std::this_thread::sleep_for(
          std::chrono::duration<double, std::milli>(remaining_ms - 0.5));
    }
    // Advance frame start by exactly one frame duration (drift-tolerant)
    if (elapsed_ms < TARGET_FRAME_MS) {
      frame_start += std::chrono::nanoseconds(
          static_cast<int64_t>(TARGET_FRAME_MS * 1e6));
    } else {
      frame_start = std::chrono::steady_clock::now();
    }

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
