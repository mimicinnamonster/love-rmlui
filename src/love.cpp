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
#include "rmlui.h"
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

#include "hotreload.h"

// Forward declaration for love:start() C function.
static int l_love_run(lua_State *L);



// Activity signaling
// Lua code (love.update / love.draw) calls _love_mark_active() to tell the
// C++ event loop "something is animating, keep framerate high".
// This is the PRIMARY mechanism for Lua-side activity signaling — it is
// faster and more reliable than setting Lua globals.
static bool g_love_activity_flag = false;

static int l_love_mark_active(lua_State *L) {
  (void)L;
  g_love_activity_flag = true;
  return 0;
}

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

  lua_pushcfunction(L, l_love_mark_active);
  lua_setglobal(L, "_love_mark_active");

  std::cout << "LOVE Lua functions registered (_love_adopt_window, "
               "_love_init_graphics, _love_mark_active)."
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
  lua_pushstring(L, "./assets");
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

  // ── Searcher hook: auto-watch all require'd files ────────────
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
        -- If the RmlUi element's event listener called StopPropagation,
        -- don't forward the event to LOVE.
        if not rmlui_love.stopped and _orig.mousepressed then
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
        if not rmlui_love.stopped and _orig.mousereleased then
          return _orig.mousereleased(x, y, b, t, c)
        end
      end

      local function cursor_over_element()
        local ok, v = pcall(function() return rmlui:IsMouseInteracting() end)
        return ok and v
      end

      h.mousemoved = function(x, y, dx, dy, t)
        local rx = math.floor(x + 0.5)
        local ry = math.floor(y + 0.5)
        local ok = pcall(function() rmlui:ProcessMouseMove(rx, ry, 0) end)
        if not ok then print("rmlui mousemoved error")
        elseif cursor_over_element() then
          return
        end
        if _orig.mousemoved then
          return _orig.mousemoved(x, y, dx, dy, t)
        end
      end

      h.wheelmoved = function(x, y, px, py, dir)
        local on_element = cursor_over_element()
        if on_element then
          pcall(function() rmlui:ProcessMouseWheel(y, 0) end)
          return
        end
        pcall(function() rmlui:ProcessMouseWheel(y, 0) end)
        if _orig.wheelmoved then
          return _orig.wheelmoved(x, y, px, py, dir)
        end
      end

      h.keypressed = function(b, s, r)
        local rmlui_handled = false
        local ok, err = pcall(function()
          local kid = love_key_to_rml(b)
          if kid > 0 then
            rmlui_handled = rmlui:ProcessKeyDown(kid, 0)
          end
        end)
        if not ok then print("rmlui keypressed error: " .. tostring(err)) end
        if not rmlui_handled and _orig.keypressed then
          return _orig.keypressed(b, s, r)
        end
      end

      h.keyreleased = function(b, s)
        local rmlui_handled = false
        local ok, err = pcall(function()
          local kid = love_key_to_rml(b)
          if kid > 0 then
            rmlui_handled = rmlui:ProcessKeyUp(kid, 0)
          end
        end)
        if not ok then print("rmlui keyreleased error: " .. tostring(err)) end
        if not rmlui_handled and _orig.keyreleased then
          return _orig.keyreleased(b, s)
        end
      end

      h.textinput = function(t)
        local rmlui_consumed = false
        local ok, err = pcall(function()
          rmlui_consumed = rmlui:ProcessTextInput(t)
        end)
        if not ok then print("rmlui textinput error: " .. tostring(err)) end
        if not rmlui_consumed and _orig.textinput then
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

            _love_has_events = _evt_cnt > 0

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

  // ---- 7. Event loop with dynamic framerate and idle detection ----
  std::cout << "LOVE: Entering event loop." << std::endl;

  // Request foreground UI scheduling quality of service.
  pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0);

  // Frame-rate targets (configurable from Lua via _love_active_fps / _love_idle_fps):
  //   - Active: ~60 fps  (16.67 ms per frame) while user interacts or animations run
  //   - Idle:   ~2 fps   (500 ms per frame) when nothing is changing
  //   - Lua can override by setting _love_keep_active = true to stay at 60 fps
  constexpr double DEFAULT_ACTIVE_FRAME_MS = 1000.0 / 60.0;
  constexpr double DEFAULT_IDLE_FRAME_MS   = 1000.0 / 2.0;
  constexpr double IDLE_THRESHOLD_MS       = 1500.0; // seconds of silence before drop

  // Cache Lua configurable values (read once after boot, then each frame).
  // Users set:  _love_active_fps = 144  /  _love_idle_fps = 1  in love.load()
  auto get_lua_fps = [&](const char *key, double default_ms) -> double {
    lua_getglobal(L, key);
    if (lua_isnumber(L, -1)) {
      double fps = lua_tonumber(L, -1);
      lua_pop(L, 1);
      return (fps > 0.0) ? (1000.0 / fps) : default_ms;
    }
    lua_pop(L, 1);
    return default_ms;
  };

  double active_frame_ms = get_lua_fps("_love_active_fps", DEFAULT_ACTIVE_FRAME_MS);
  double idle_frame_ms   = get_lua_fps("_love_idle_fps",   DEFAULT_IDLE_FRAME_MS);
  double target_frame_ms = active_frame_ms;

  auto last_activity = std::chrono::steady_clock::now();
  auto last_frame    = std::chrono::steady_clock::now();

  while (true) {
    // Sleep until next frame
    {
      auto now = std::chrono::steady_clock::now();
      double elapsed_ms = std::chrono::duration<double, std::milli>(now - last_frame).count();
      double remaining_ms = target_frame_ms - elapsed_ms;

      if (remaining_ms > 0.5) {
        if (target_frame_ms >= idle_frame_ms * 0.5) {
          // Idle-ish: use SDL_WaitEventTimeout so any input wakes us instantly
          sdl_wait_for_event_timeout(static_cast<int>(remaining_ms - 0.5));
        } else {
          // Active: plain sleep
          std::this_thread::sleep_for(
              std::chrono::duration<double, std::milli>(remaining_ms - 0.5));
        }
      }

      // Frame start tracking.
      // In active mode (high fps) we use drift-tolerant advancement so the
      // 60 fps cadence stays stable even when sleep_for wakes up slightly
      // late.  In idle mode we simply reset to now since cadence doesn't
      // matter and SDL_WaitEventTimeout may return early on input.
      now = std::chrono::steady_clock::now();
      elapsed_ms = std::chrono::duration<double, std::milli>(now - last_frame).count();
      if (target_frame_ms < idle_frame_ms * 0.5) {
        // Active mode — drift-tolerant
        if (elapsed_ms < target_frame_ms) {
          last_frame += std::chrono::nanoseconds(
              static_cast<int64_t>(target_frame_ms * 1e6));
        } else {
          last_frame = now;
        }
      } else {
        // Idle mode — just reset to now (avoids drift after early wake)
        last_frame = now;
      }
    }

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

    // FPS counter (running average, updated once per second)
    {
      static int fps_frame_count = 0;
      static auto fps_timer = std::chrono::steady_clock::now();
      static int fps_current = 0;

      fps_frame_count++;
      auto fps_now = std::chrono::steady_clock::now();
      double fps_elapsed = std::chrono::duration<double>(fps_now - fps_timer).count();
      if (fps_elapsed >= 1.0) {
        fps_current = static_cast<int>(fps_frame_count / fps_elapsed);
        fps_frame_count = 0;
        fps_timer = fps_now;
      }

      RmlUi::Get().UpdateFpsOverlay(fps_current);
    }

    // Hot reload
    //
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
    // If any watched file changed, cleanly exit the event loop so
    // main.cpp can re-initialise everything from scratch.
    lua_getglobal(L, "_love_restart");
    if (lua_toboolean(L, -1)) {
      lua_pop(L, 1);
      std::cout << "\xF0\x9F\x94\x84 Hot restart requested, exiting event loop.\n";
      break;
    }
    lua_pop(L, 1);

    // Determine if anything is active (idle detection)
    //
    // Multiple signals feed into idle detection — any one can keep the
    // framerate at its active target or wake the app back up:
    //
    //   Source               | Mechanism                         | Coverage
    //   ---------------------|-----------------------------------|---------
    //   User input           | _love_has_events (set by closure) | Mouse, keyboard, touch, etc.
    //   Lua game code        | g_love_activity_flag              | _love_mark_active() called in love.update/draw
    //   Lua manual override  | _love_keep_active global          | Set to true for unconditional 60 fps
    //   RmlUi CSS animations | context->GetNextUpdateDelay()==0  | CSS transitions, keyframes, smooth-scroll
    //   Unpumped SDL events  | sdl_has_pending_events()          | Input arriving between pump calls

    // 1. Lua-side signals
    lua_getglobal(L, "_love_has_events");
    bool had_events = lua_toboolean(L, -1);
    lua_pop(L, 1);

    lua_getglobal(L, "_love_keep_active");
    bool keep_active = lua_toboolean(L, -1);
    lua_pop(L, 1);

    // 2. C-side signals (faster path, avoids Lua lookup)
    bool activity_ping = g_love_activity_flag;
    g_love_activity_flag = false;  // consume

    // 3. RmlUi signals — GetNextUpdateDelay() returns 0 when CSS
    //    animations/transitions are actively running (the context itself
    //    calls RequestNextUpdate(0) during animation playback).  Once all
    //    animations complete it returns a very large value and we can idle.
    double rmlui_delay = RmlUi::Get().GetNextUpdateDelay();
    bool rmlui_animating = (rmlui_delay >= 0.0 && rmlui_delay < 100.0);

    // 4. SDL signals
    bool pending_events = sdl_has_pending_events();

    bool is_active = had_events || keep_active || activity_ping
                  || rmlui_animating
                  || pending_events;

    auto now = std::chrono::steady_clock::now();
    if (is_active) {
      last_activity = now;
      target_frame_ms = active_frame_ms;
    } else {
      double idle_ms = std::chrono::duration<double, std::milli>(now - last_activity).count();
      if (idle_ms > IDLE_THRESHOLD_MS) {
        target_frame_ms = idle_frame_ms;
      } else {
        // Not idle long enough yet — keep running at full rate
        target_frame_ms = active_frame_ms;
      }
    }
  }

  lua_pop(L, 1);
  std::cout << "LOVE: Event loop exited." << std::endl;
  return 0;
}
