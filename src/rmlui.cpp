#include "rmlui.h"
#include "sdl.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Input.h>
#include <RmlUi/Lua/Lua.h>
#include <RmlUi/Lua/LuaType.h>
#include <chrono>
#include <iostream>
#include <lua.h>
#include <unordered_map>

#include <common/runtime.h>
#include <modules/graphics/Graphics.h>
#include <modules/love/love.h>
#include <modules/window/Window.h>

static int l_rmlui_with_love(lua_State *L) {
  lua_getglobal(L, "love");

  lua_getglobal(L, "love");
  lua_getfield(L, -1, "graphics");

  if (lua_istable(L, -1)) {
    lua_getfield(L, -1, "present");
    if (lua_isfunction(L, -1)) {
      // Save original present
      lua_pushvalue(L, -1);
      lua_setfield(L, -3, "_orig_present");
      lua_pop(L, 1);

      // Install wrapper
      lua_pushcfunction(L, [](lua_State *L_) -> int {
        auto *gfx = love::Module::getInstance<love::graphics::Graphics>(
            love::Module::M_GRAPHICS);
        if (gfx)
          gfx->flushBatchedDraws();

        sdl_render_rmlui_frame();

        lua_getglobal(L_, "love");
        lua_getfield(L_, -1, "graphics");
        lua_getfield(L_, -1, "_orig_present");
        if (lua_isfunction(L_, -1)) {
          lua_call(L_, 0, 0);
        } else {
          lua_pop(L_, 1);
        }
        lua_pop(L_, 2);

        return 0;
      });
      lua_setfield(L, -2, "present");
    }
  }
  lua_pop(L, 2);
  std::cout << "Present hook installed (separate GL contexts)." << std::endl;

  std::string handler_hook_code = R"rml(
    rmlui_love = {}
    if type(Event) == "table" then
      local _stop = Event.StopPropagation
      Event.StopPropagation = function(self)
        rmlui_love.stopped = true
        return _stop(self)
      end
      local _istop = Event.StopImmediatePropagation
      Event.StopImmediatePropagation = function(self)
        rmlui_love.stopped = true
        return _istop(self)
      end
    end
    local _orig = {}
    local h = love.handlers
    if h then
        for k, v in pairs(h) do _orig[k] = v end

        h.mousepressed = function(x, y, b, t, c)
            rmlui_love.stopped = false
            local rx = math.floor(x + 0.5)
            local ry = math.floor(y + 0.5)
            print("mousepressed: " .. rx .. "," .. ry .. " stopped=" .. tostring(rmlui_love.stopped) .. " hover=" .. tostring(rmlui.hover_element and rmlui.hover_element.id))
            local ok, err = pcall(function()
                rmlui:ProcessMouseMove(rx, ry, 0)
                rmlui:ProcessMouseButtonDown(b - 1, 0)
            end)
            if not ok then print("rmlui mousepressed error: " .. tostring(err)) end
            local blocked = rmlui_love.stopped
            print("mousepressed result: stopped=" .. tostring(blocked) .. " -> " .. (blocked and "BLOCKED" or "Love"))
            if not blocked and _orig.mousepressed then
                return _orig.mousepressed(x, y, b, t, c)
            end
        end
        h.mousereleased = function(x, y, b, t, c)
            rmlui_love.stopped = false
            local rx = math.floor(x + 0.5)
            local ry = math.floor(y + 0.5)
            print("mousereleased: " .. rx .. "," .. ry)
            local ok, err = pcall(function()
                rmlui:ProcessMouseMove(rx, ry, 0)
                rmlui:ProcessMouseButtonUp(b - 1, 0)
            end)
            if not ok then print("rmlui mousereleased error: " .. tostring(err)) end
            local blocked = rmlui_love.stopped
            print("mousereleased result: stopped=" .. tostring(blocked) .. " -> " .. (blocked and "BLOCKED" or "Love"))
            if not blocked and _orig.mousereleased then
                return _orig.mousereleased(x, y, b, t, c)
            end
        end
        h.mousemoved = function(x, y, dx, dy, t)
            local ok, err = pcall(function()
                local rx = math.floor(x + 0.5)
                local ry = math.floor(y + 0.5)
                rmlui:ProcessMouseMove(rx, ry, 0)
            end)
            if not ok then print("rmlui mousemoved error: " .. tostring(err)) end
            if _orig.mousemoved then
                return _orig.mousemoved(x, y, dx, dy, t)
            end
        end
        h.wheelmoved = function(x, y, px, py, dir)
            local rmlui_consumed = false
            local ok, err = pcall(function()
                rmlui_consumed = not rmlui:ProcessMouseWheel(y, 0)
            end)
            if not ok then print("rmlui wheelmoved error: " .. tostring(err)) end
            if not rmlui_consumed and _orig.wheelmoved then
                return _orig.wheelmoved(x, y, px, py, dir)
            end
        end
        h.keypressed = function(b, s, r)
            local rmlui_handled = false
            local ok, err = pcall(function()
                local kid = love_key_to_rml(b)
                if kid > 0 then
                    rmlui_handled = not rmlui:ProcessKeyDown(kid, 0)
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
                    rmlui_handled = not rmlui:ProcessKeyUp(kid, 0)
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
                rmlui_consumed = not rmlui:ProcessTextInput(t)
            end)
            if not ok then print("rmlui textinput error: " .. tostring(err)) end
            if not rmlui_consumed and _orig.textinput then
                return _orig.textinput(t)
            end
        end
    end
  )rml";

  luaL_loadstring(L, handler_hook_code.c_str());
  if (lua_pcall(L, 0, 0, 0) != 0) {
    std::cerr << "Error installing handler hooks: " << lua_tostring(L, -1)
              << std::endl;
    lua_pop(L, 1);
  }

  lua_pop(L, 1); // pop love table

  std::cout << "RmlUi input hooks installed." << std::endl;
  return 1;
}

static int luaopen_rmlui(lua_State *L) {
  // --- Register love_key_to_rml (key mapping utility) ---
  lua_pushcfunction(L, [](lua_State *L_) -> int {
    const char *key = luaL_checkstring(L_, 1);
    extern Rml::Input::KeyIdentifier love_key_to_rml(const std::string &key);
    Rml::Input::KeyIdentifier k = love_key_to_rml(key);
    lua_pushinteger(L_, (int)k);
    return 1;
  });
  lua_setglobal(L, "love_key_to_rml");

  // --- Register _rmlui_create_love_window (called by setMode wrapper) ---
  lua_pushcfunction(L, [](lua_State *L_) -> int {
    int w = luaL_checkinteger(L_, 1);
    int h = luaL_checkinteger(L_, 2);
    if (!sdl_get_window("love-rmlui", w, h, SDL_WINDOW_RESIZABLE)) {
      lua_pushboolean(L_, false);
      return 1;
    }
    lua_pushboolean(L_, true);
    return 1;
  });
  lua_setglobal(L, "_rmlui_create_love_window");

  // Lazily initialise RmlUi (SDL window, renderer, context, panel viewport).
  {
    int width = 800, height = 600;
    SDL_GetWindowSize(g_window, &width, &height);
    if (!sdl_get_window("rmlui", width, height, SDL_WINDOW_RESIZABLE)) {
      std::cerr << "_rmlui_ensure_subsystem: sdl_get_window failed."
                << std::endl;
    } else {
      SDL_GetWindowSize(g_window, &width, &height);

      sdl_make_rmlui_context_current();
      RmlUi::Get().Init(width, height, L);

      // Configure the panel viewport (bottom-right overlay area).
      RmlUi::Get().SetPanelViewport(width, height, 0, 0);

      // Register WithLove on the Context methods table so rmlui:WithLove()
      // works. This runs after RmlUi::Init() has set up the "Context" global
      // via RegisterTypes().
      lua_getglobal(L, "Context");
      if (lua_istable(L, -1)) {
        lua_pushcfunction(L, l_rmlui_with_love);
        lua_setfield(L, -2, "WithLove");
        lua_pop(L, 1);
      } else {
        lua_pop(L, 1);
      }

      sdl_restore_previous_context();

      std::cout << "RmlUi subsystem initialised (" << width << "x" << height
                << ")." << std::endl;
    }
  }

  // --- Install require hook for love.window.setMode and love.graphics.present
  // ---
  luaL_loadstring(L, R"lua(
        do
            local _orig_require = require
            require = function(name)
                local mod = _orig_require(name)
                if name == "love.window" and love and love.window and love.window.setMode then
                    -- Replace setMode: create our SDL window, then adopt it into
                    -- LOVE (handled by love.cpp's functions).
                    love.window.setMode = function(w, h, flags)
                        local ok, err = pcall(_rmlui_create_love_window, w, h)
                        if not ok then
                            print("RmlUi window error: " .. tostring(err))
                            return false
                        end
                        local ok2, err2 = pcall(_love_adopt_window)
                        if not ok2 then
                            print("LOVE adopt error: " .. tostring(err2))
                            return false
                        end
                        local ok3, err3 = pcall(_love_init_graphics, w, h)
                        if not ok3 then
                            print("LOVE graphics init error: " .. tostring(err3))
                            return false
                        end
                        return true, w, h
                    end
                    require = _orig_require -- bring back og
                end
                return mod
            end
        end
    )lua");
  if (lua_pcall(L, 0, 0, 0) != 0) {
    std::cerr << "Error installing require hook: " << lua_tostring(L, -1)
              << std::endl;
    lua_pop(L, 1);
  }

  // Return the rmlui module table.
  lua_newtable(L);
  lua_pushboolean(L, 1);
  lua_setfield(L, -2, "loaded");

  std::cout << "RmlUi module loaded (hooks installed)." << std::endl;
  return 1;
}

// ===========================================================================
// Preloader registration (called from main.cpp)
// ===========================================================================
void rmlui_init(lua_State *L) {
  lua_getglobal(L, "package");
  lua_getfield(L, -1, "preload");
  lua_pushcfunction(L, luaopen_rmlui);
  lua_setfield(L, -2, "rmlui");
  lua_pop(L, 2);
  std::cout << "RmlUi preloader registered (package.preload[\"rmlui\"])."
            << std::endl;
}

// ===========================================================================
// RmlUi class implementation
// ===========================================================================

void RmlUi::Init(int width, int height, lua_State *L) {
  screen_height = height;
  Rml::String init_message;
  if (!RmlGL3::Initialize(&init_message)) {
    std::cerr << "Failed to initialize GL: " << init_message << std::endl;
    return;
  }

  renderer = new RenderInterface_GL3();
  Rml::SetRenderInterface(renderer);

  Rml::SetSystemInterface(this);
  Rml::Initialise();
  context = Rml::CreateContext("main", Rml::Vector2i(width, height));

  // Load a font for RmlUi
  if (!Rml::LoadFontFace("/System/Library/Fonts/Supplemental/Arial.ttf")) {
    std::cout << "Warning: Could not load Arial font" << std::endl;
  }

  if (renderer) {
    renderer->SetViewport(width, height);
  }

  // Initialize RmlUi's Lua bindings on the existing Lua state.
  Rml::Lua::Initialise(L);

  // Push the RmlUi context as the "rmlui" global.
  // Input hooks and Lua scripts use it directly via rmlui:Method().
  Rml::Lua::LuaType<Rml::Context>::push(L, context, false);
  lua_setglobal(L, "rmlui");
}

void RmlUi::SetPanelViewport(int w, int h, int offset_x, int offset_y) {
  if (renderer) {
    int viewport_y = screen_height - offset_y - h;
    renderer->SetViewport(w, h, offset_x, viewport_y);
    if (context) {
      context->SetDimensions(Rml::Vector2i(w, h));
    }
  }
}

void RmlUi::Update(float dt) {
  if (context) {
    context->Update();
  }
}

void RmlUi::Render() {
  if (context && renderer) {
    renderer->BeginFrame();
    context->Render();
    renderer->EndFrame();
  }
}

double RmlUi::GetElapsedTime() {
  static auto start_time = std::chrono::high_resolution_clock::now();
  auto now = std::chrono::high_resolution_clock::now();
  std::chrono::duration<double> elapsed = now - start_time;
  return elapsed.count();
}

void RmlUi::SetMouseCursor(const Rml::String &cursor_name) {
  (void)cursor_name;
}

// ===========================================================================
// LOVE → RmlUi key mapping
// ===========================================================================

Rml::Input::KeyIdentifier love_key_to_rml(const std::string &key) {
  static const std::unordered_map<std::string, Rml::Input::KeyIdentifier>
      key_map = {
          {"space", Rml::Input::KI_SPACE},
          {"backspace", Rml::Input::KI_BACK},
          {"tab", Rml::Input::KI_TAB},
          {"return", Rml::Input::KI_RETURN},
          {"escape", Rml::Input::KI_ESCAPE},
          {"delete", Rml::Input::KI_DELETE},
          {"insert", Rml::Input::KI_INSERT},
          {"home", Rml::Input::KI_HOME},
          {"end", Rml::Input::KI_END},
          {"pageup", Rml::Input::KI_PRIOR},
          {"pagedown", Rml::Input::KI_NEXT},
          {"up", Rml::Input::KI_UP},
          {"down", Rml::Input::KI_DOWN},
          {"left", Rml::Input::KI_LEFT},
          {"right", Rml::Input::KI_RIGHT},
          {"lshift", Rml::Input::KI_LSHIFT},
          {"rshift", Rml::Input::KI_RSHIFT},
          {"lctrl", Rml::Input::KI_LCONTROL},
          {"rctrl", Rml::Input::KI_RCONTROL},
          {"lalt", Rml::Input::KI_LMENU},
          {"ralt", Rml::Input::KI_RMENU},
          {"capslock", Rml::Input::KI_CAPITAL},
          {"numlock", Rml::Input::KI_NUMLOCK},
          {"scrolllock", Rml::Input::KI_SCROLL},
          {"f1", Rml::Input::KI_F1},
          {"f2", Rml::Input::KI_F2},
          {"f3", Rml::Input::KI_F3},
          {"f4", Rml::Input::KI_F4},
          {"f5", Rml::Input::KI_F5},
          {"f6", Rml::Input::KI_F6},
          {"f7", Rml::Input::KI_F7},
          {"f8", Rml::Input::KI_F8},
          {"f9", Rml::Input::KI_F9},
          {"f10", Rml::Input::KI_F10},
          {"f11", Rml::Input::KI_F11},
          {"f12", Rml::Input::KI_F12},
      };

  auto it = key_map.find(key);
  if (it != key_map.end()) {
    return it->second;
  }

  // Handle single character keys (a-z, 0-9)
  if (key.length() == 1) {
    char c = key[0];
    if (c >= 'a' && c <= 'z') {
      return (Rml::Input::KeyIdentifier)((int)Rml::Input::KI_A + (c - 'a'));
    }
    if (c >= '0' && c <= '9') {
      return (Rml::Input::KeyIdentifier)((int)Rml::Input::KI_0 + (c - '0'));
    }
  }

  return Rml::Input::KI_UNKNOWN;
}
