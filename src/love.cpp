// Warning: this is a hack with UB confined to this translation unit.
// If you have problems setting up a window on some platform, this could
// be the reason. The #define-private-public trick temporarily makes all
// of LOVE's sdl::Window members public so we can inject our own SDL window
// handle. This is necessary because LOVE exposes no public setter for its
// internal window/glcontext fields.
#define private public
#include <modules/window/sdl/Window.h>
#undef private

#include "love.h"
#include "rmlui.h"
#include "sdl.h"

#include <chrono>
#include <common/Variant.h>
#include <common/runtime.h>
#include <iostream>
#include <modules/graphics/Graphics.h>
#include <modules/love/love.h>
#include <modules/window/Window.h>
#include <thread>

#include "hotreload.h"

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
  // On hot-restart, wnd->window may already be our g_window, so skip close.
  if (wnd->window != g_window) {
    wnd->close();
  }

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

/// Detach our SDL window from LOVE's window module so that Lua GC
/// (during lua_close) doesn't call SDL_DestroyWindow on it.
void love_detach_window() {
  auto *wnd = static_cast<love::window::sdl::Window *>(
      love::Module::getInstance<love::window::Window>(love::Module::M_WINDOW));
  if (wnd) {
    wnd->window = nullptr;
    wnd->glcontext = nullptr;
    wnd->open = false;
  }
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

// love:run_loop()
static int l_love_run(lua_State *L) {
  // Flag so main.cpp knows LOVE's event loop was entered.
  lua_pushboolean(L, 1);
  lua_setglobal(L, "_love_running");

  std::cout << "LOVE: Starting boot + event loop..." << std::endl;

  // Make LOVE's GL context current — it may have been switched by RmlUi
  // or left in an unknown state after restart.
  sdl_make_love_context_current();

  // arg table
  lua_newtable(L);
  lua_pushstring(L, "love");
  lua_rawseti(L, -2, 0);
  lua_pushstring(L, g_asset_root.c_str());
  lua_rawseti(L, -2, 1);
  // Force OpenGL-only via command-line args — Metal crashes with our shared-GL-context setup
  lua_pushstring(L, "--excluderenderers");
  lua_rawseti(L, -2, 2);
  lua_pushstring(L, "metal");
  lua_rawseti(L, -2, 3);
  lua_setglobal(L, "arg");

  // cache "main" to prevent reload
  lua_getglobal(L, "package");
  lua_getfield(L, -1, "loaded");
  lua_pushstring(L, "main");
  lua_pushboolean(L, 1);
  lua_settable(L, -3);
  lua_pop(L, 2);

  // require love.boot
  lua_getglobal(L, "require");
  lua_pushstring(L, "love.boot");
  lua_call(L, 1, 1);
  lua_pop(L, 1);

  // love.boot()
  lua_getglobal(L, "love");
  lua_getfield(L, -1, "boot");
  if (lua_pcall(L, 0, 0, 0) != LUA_OK) {
    std::cerr << "love.boot() error: " << lua_tostring(L, -1) << std::endl;
    lua_pop(L, 2);
    return 0;
  }

  // love.init()
  lua_getfield(L, -1, "init");
  if (lua_pcall(L, 0, 0, 0) != LUA_OK) {
    std::cerr << "love.init() error: " << lua_tostring(L, -1) << std::endl;
    lua_pop(L, 2);
    return 0;
  }
  lua_pop(L, 1);

  // Searcher hook: auto-watch all require'd files
  // Installed AFTER LOVE's filesystem searcher is in place (set up by
  // love.boot/love.init), so _orig captures the right searcher.
  luaL_loadstring(L, R"lua(
    -- Path resolver: LOVE's virtual paths -> real OS paths
    if love and love.filesystem and love.filesystem.getSource then
      local _src = love.filesystem.getSource()
      _love_resolve_path = function(path)
        if path:sub(1,1) == "/" then return path end
        return _src .. "/" .. path
      end
    end

    -- Auto-watch require'd files
    if _love_add_watch then
      local _orig = package.searchers[2]
      package.searchers[2] = function(name)
        local loader = _orig(name)
        if type(loader) == "function" then
          local info = debug.getinfo(loader, "S")
          if info and info.source then
            local path = info.source:match("^@(.+)")
            if path then
              if _love_resolve_path then
                local resolved = _love_resolve_path(path)
                if resolved then path = resolved end
              end
              _love_add_watch(path)
            end
          end
        end
        return loader
      end
    end
  )lua");
  if (lua_pcall(L, 0, 0, 0) != 0) {
    std::cerr << "searcher hook: " << lua_tostring(L, -1) << std::endl;
    lua_pop(L, 1);
  }

  std::cout << "LOVE: Initialisation complete." << std::endl;

  // love.init() recreates love.handlers, which discards RmlUi's event
  // hooks.  Re-apply them so input still reaches RmlUi.
  luaL_loadstring(L, R"lua(
    -- LOVE handler hooks that route input to RmlUi before LOVE sees it.
    -- Each handler:
    --   1. Routes the event to RmlUi (pcall-guarded).
    --   2. If RmlUi's Event.StopPropagation was called, the event is NOT
    --      forwarded to LOVE.
    --   3. Otherwise, the original LOVE handler runs.

    -- StopPropagation bridge
    rmlui_love = {}
    if type(Event) == "table" then
      local _stop = Event.StopPropagation
      Event.StopPropagation = function(self)
        rmlui_love.stopped = true
        local ok, err = pcall(_stop, self)
        if not ok then print("rmlui: _stop error: " .. tostring(err)) end
      end
      local _istop = Event.StopImmediatePropagation
      Event.StopImmediatePropagation = function(self)
        rmlui_love.stopped = true
        return _istop(self)
      end
    end

    -- Save originals and install hooks
    local _orig = {}
    local h = love.handlers
    if h then
      for k, v in pairs(h) do _orig[k] = v end

      h.mousepressed = function(x, y, b, t, c)
        rmlui_love.stopped = false
        local rx = math.floor(x + 0.5)
        local ry = math.floor(y + 0.5)
        local ok, err = pcall(function()
          rmlui:ProcessMouseMove(rx, ry, 0)
          rmlui:ProcessMouseButtonDown(b - 1, 0)
        end)
        if not ok then print("rmlui mousepressed error: " .. tostring(err)) end
        local eid = _rmlui_element_id_at(rx, ry)
        if rmlui_love.stopped or eid == "hello-btn" then
          return
        end
        if _orig.mousepressed then
          return _orig.mousepressed(x, y, b, t, c)
        end
      end

      h.mousereleased = function(x, y, b, t, c)
        rmlui_love.stopped = false
        local rx = math.floor(x + 0.5)
        local ry = math.floor(y + 0.5)
        local ok, err = pcall(function()
          rmlui:ProcessMouseMove(rx, ry, 0)
          rmlui:ProcessMouseButtonUp(b - 1, 0)
        end)
        if not ok then print("rmlui mousereleased error: " .. tostring(err)) end
        local eid = _rmlui_element_id_at(rx, ry)
        if rmlui_love.stopped or eid == "hello-btn" then
          return
        end
        if _orig.mousereleased then
          return _orig.mousereleased(x, y, b, t, c)
        end
      end

      h.mousemoved = function(x, y, dx, dy, t)
        local rx = math.floor(x + 0.5)
        local ry = math.floor(y + 0.5)
        local ok = pcall(function() rmlui:ProcessMouseMove(rx, ry, 0) end)
        if not ok then print("rmlui mousemoved error") end
        local eid = _rmlui_element_id_at(rx, ry)
        if eid == "hello-btn" then
          return
        end
        if _orig.mousemoved then
          return _orig.mousemoved(x, y, dx, dy, t)
        end
      end

      h.wheelmoved = function(x, y, px, py, dir)
        pcall(function() rmlui:ProcessMouseWheel(y, 0) end)
        local mx, my = love.mouse.getPosition()
        local eid = _rmlui_element_id_at(math.floor(mx + 0.5), math.floor(my + 0.5))
        if eid ~= "hello-btn" and _orig.wheelmoved then
          return _orig.wheelmoved(x, y, px, py, dir)
        end
      end

      h.keypressed = function(b, s, r)
        pcall(function()
          local kid = love_key_to_rml(b)
          if kid > 0 then rmlui:ProcessKeyDown(kid, 0) end
        end)
        if _orig.keypressed then
          return _orig.keypressed(b, s, r)
        end
      end

      h.keyreleased = function(b, s)
        pcall(function()
          local kid = love_key_to_rml(b)
          if kid > 0 then rmlui:ProcessKeyUp(kid, 0) end
        end)
        if _orig.keyreleased then
          return _orig.keyreleased(b, s)
        end
      end

      h.resize = function(w, h)
        pcall(function() _rmlui_resize(w, h) end)
        if _orig.resize then
          return _orig.resize(w, h)
        end
      end

      h.textinput = function(t)
        pcall(function() rmlui:ProcessTextInput(t) end)
        if _orig.textinput then
          return _orig.textinput(t)
        end
      end
    end
  )lua");
  if (lua_pcall(L, 0, 0, 0) != 0) {
    std::cerr << "rmlui rehook: " << lua_tostring(L, -1) << std::endl;
    lua_pop(L, 1);
  }

  // Boot-time Lua initialisation — re-runs every restart cycle.
  // Calls love.load(), steps the timer, then returns the per-frame
  // event-loop function.
  luaL_loadstring(L, R"lua(
        if love.load then
            love.load(love.parsedGameArguments, love.rawGameArguments)
        end

        if love.timer then
            love.timer.step()
        end

        return function()
            local _evt_cnt = 0

            if love.event then
                love.event.pump()
                for name, a, b, c, d, e, f, g, h in love.event.poll() do
                    if name == "quit" then
                        if c or not love.quit or not love.quit() then
                            return a or 0, b
                        end
                    end
                    love.handlers[name](a, b, c, d, e, f, g, h)
                    _evt_cnt = _evt_cnt + 1
                end
            end

            local dt = love.timer and love.timer.step() or 0
            _love_frame_dt = dt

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

  // Event loop (fixed 60 fps)
  std::cout << "LOVE: Entering event loop." << std::endl;

  constexpr auto frame_duration = std::chrono::nanoseconds(16666667); // 1/60 ≈ 16.67ms
  auto next_frame = std::chrono::steady_clock::now();

  while (true) {
    next_frame += frame_duration;

    // Run the Lua event closure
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

    // Hot reload
#ifndef NDEBUG
    {
      std::string changed_path;
      while (g_file_watcher.poll(changed_path)) {
        lua_getglobal(L, "_love_on_file_changed");
        lua_pushstring(L, changed_path.c_str());
        if (lua_pcall(L, 1, 0, 0) != LUA_OK) {
          std::cerr << "_love_on_file_changed: " << lua_tostring(L, -1)
                    << std::endl;
          lua_pop(L, 1);
        }
      }
    }
#endif

    // Hot restart
    lua_getglobal(L, "_love_restart");
    if (lua_toboolean(L, -1)) {
      lua_pop(L, 1);
      std::cout << "\xF0\x9F\x94\x84 Hot restart requested, exiting event loop.\n";
      break;
    }
    lua_pop(L, 1);

    // Frame pacing: sleep until the next 60 Hz tick.
    // Using sleep_until() instead of sleep_for(x - elapsed) to get
    // automatic drift compensation: if a frame overruns, next_frame
    // will already be in the past and the sleep is skipped, naturally
    // resynchronizing on the following tick.
    std::this_thread::sleep_until(next_frame);
  }

  lua_pop(L, 1);
  std::cout << "LOVE: Event loop exited." << std::endl;
  return 0;
}
