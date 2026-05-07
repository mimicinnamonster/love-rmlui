#include "rmlui.h"
#include "sdl.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Input.h>
#include <RmlUi/Lua/Lua.h>
#include <RmlUi/Lua/LuaType.h>
#include <chrono>
#include <iostream>
#include <unordered_map>

#include <common/runtime.h>
#include <modules/graphics/Graphics.h>
#include <modules/window/Window.h>
#include <modules/love/love.h>

// ===========================================================================
// Present hook
//
// Replaces love.graphics.present so that after LOVE flushes its batched draws
// we switch to the RmlUi GL context, render the RmlUi overlay, switch back,
// and then call the original present (endPass + swap).
// ===========================================================================
static void install_present_hook(lua_State *L) {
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
                auto *gfx = love::Module::getInstance<love::graphics::Graphics>(love::Module::M_GRAPHICS);
                if (gfx) gfx->flushBatchedDraws();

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
}

// ===========================================================================
// Input wrappers
//
// Forward LOVE input events to RmlUi before dispatching to the original LOVE
// handlers.  Uses the rmlui_context global (set up by RmlUi::Init) and the
// rmlui_panel_offset_{x,y} globals.
// ===========================================================================
static void install_input_wrappers(lua_State *L) {
    lua_getglobal(L, "love");

    std::string handler_hook_code = R"rml(
        local _orig = {}
        local h = love.handlers
        if h then
            for k, v in pairs(h) do _orig[k] = v end

            h.mousepressed = function(x, y, b, t, c)
                local ok, err = pcall(function()
                    local rx = math.floor(x - rmlui_panel_offset_x + 0.5)
                    local ry = math.floor(y - rmlui_panel_offset_y + 0.5)
                    rmlui_context:ProcessMouseMove(rx, ry, 0)
                    rmlui_context:ProcessMouseButtonDown(b - 1, 0)
                end)
                if not ok then print("rmlui mousepressed error: " .. tostring(err)) end
                if _orig.mousepressed then
                    return _orig.mousepressed(x, y, b, t, c)
                end
            end
            h.mousereleased = function(x, y, b, t, c)
                local ok, err = pcall(function()
                    local rx = math.floor(x - rmlui_panel_offset_x + 0.5)
                    local ry = math.floor(y - rmlui_panel_offset_y + 0.5)
                    rmlui_context:ProcessMouseMove(rx, ry, 0)
                    rmlui_context:ProcessMouseButtonUp(b - 1, 0)
                end)
                if not ok then print("rmlui mousereleased error: " .. tostring(err)) end
                if _orig.mousereleased then
                    return _orig.mousereleased(x, y, b, t, c)
                end
            end
            h.mousemoved = function(x, y, dx, dy, t)
                local ok, err = pcall(function()
                    local rx = math.floor(x - rmlui_panel_offset_x + 0.5)
                    local ry = math.floor(y - rmlui_panel_offset_y + 0.5)
                    rmlui_context:ProcessMouseMove(rx, ry, 0)
                end)
                if not ok then print("rmlui mousemoved error: " .. tostring(err)) end
                if _orig.mousemoved then
                    return _orig.mousemoved(x, y, dx, dy, t)
                end
            end
            h.wheelmoved = function(x, y, px, py, dir)
                local ok, err = pcall(function()
                    rmlui_context:ProcessMouseWheel(y, 0)
                end)
                if not ok then print("rmlui wheelmoved error: " .. tostring(err)) end
                if _orig.wheelmoved then
                    return _orig.wheelmoved(x, y, px, py, dir)
                end
            end
            h.keypressed = function(b, s, r)
                local rmlui_handled = false
                local ok, err = pcall(function()
                    local kid = love_key_to_rml(b)
                    if kid > 0 then
                        -- ProcessKeyDown returns true when NOT consumed
                        rmlui_handled = not rmlui_context:ProcessKeyDown(kid, 0)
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
                        rmlui_handled = not rmlui_context:ProcessKeyUp(kid, 0)
                    end
                end)
                if not ok then print("rmlui keyreleased error: " .. tostring(err)) end
                if not rmlui_handled and _orig.keyreleased then
                    return _orig.keyreleased(b, s)
                end
            end
            h.textinput = function(t)
                local ok, err = pcall(function()
                    rmlui_context:ProcessTextInput(t)
                end)
                if not ok then print("rmlui textinput error: " .. tostring(err)) end
                if _orig.textinput then
                    return _orig.textinput(t)
                end
            end
        end
    )rml";

    luaL_loadstring(L, handler_hook_code.c_str());
    if (lua_pcall(L, 0, 0, 0) != 0) {
        std::cerr << "Error installing handler hooks: " << lua_tostring(L, -1) << std::endl;
        lua_pop(L, 1);
    }

    lua_pop(L, 1); // pop love table

    std::cout << "RmlUi input hooks installed (RmlUi Lua API)." << std::endl;
}

// ===========================================================================
// _rmlui_on_window_created  (C callback)
//
// Called from the love.window.setMode wrapper after the SDL window is created.
// This is where we actually create the RmlUi GL context and initialise RmlUi.
// ===========================================================================
static int l_rmlui_on_window_created(lua_State *L) {
    auto *w = love::Module::getInstance<love::window::Window>(love::Module::M_WINDOW);
    if (!w) {
        std::cerr << "RmlUi: LOVE window module not available." << std::endl;
        return 0;
    }

    love::setDeprecationOutputEnabled(false);

    // Store window handle and create a second GL context for RmlUi
    sdl_setup_window((SDL_Window *)w->getHandle());

    int width = w->getWidth();
    int height = w->getHeight();

    // Switch to RmlUi's GL context and initialise
    sdl_make_rmlui_context_current();
    RmlUi::Get().Init(width, height, L);

    // Configure the panel viewport (bottom-right overlay area)
    int panel_w = width - 20;
    int panel_h = 120;
    int panel_x = 10;
    int panel_y = height - panel_h - 10;
    RmlUi::Get().SetPanelViewport(panel_w, panel_h, panel_x, panel_y);

    // Expose panel offset to Lua (used by input wrappers)
    lua_pushinteger(L, panel_x);
    lua_setglobal(L, "rmlui_panel_offset_x");
    lua_pushinteger(L, panel_y);
    lua_setglobal(L, "rmlui_panel_offset_y");

    // Switch back to LOVE's GL context
    sdl_make_love_context_current();

    std::cout << "RmlUi initialised in separate GL context." << std::endl;

    // Install input forwarding (love.handlers exist at this point)
    install_input_wrappers(L);

    std::cout << "RmlUi input hooks installed." << std::endl;
    return 0;
}

// ===========================================================================
// Preloader for require "rmlui"
//
// Registers utility functions, the window-created callback, and installs
// the present hook and the require interceptor for love.window.setMode.
// ===========================================================================
static int luaopen_rmlui(lua_State *L) {
    // --- Register love_key_to_rml (key mapping utility) ---
    lua_pushcfunction(L, [](lua_State *L_) -> int {
        const char *key = luaL_checkstring(L_, 1);
        // Forward-declared static function from below
        extern Rml::Input::KeyIdentifier love_key_to_rml(const std::string& key);
        Rml::Input::KeyIdentifier k = love_key_to_rml(key);
        lua_pushinteger(L_, (int)k);
        return 1;
    });
    lua_setglobal(L, "love_key_to_rml");

    // --- Register _rmlui_on_window_created (called by setMode wrapper) ---
    lua_pushcfunction(L, l_rmlui_on_window_created);
    lua_setglobal(L, "_rmlui_on_window_created");

    // --- Register present-hook installer (called when love.graphics is loaded) ---
    // install_present_hook is a static function above; wrap it in a C callback.
    lua_pushcfunction(L, [](lua_State *L_) -> int {
        install_present_hook(L_);
        return 0;
    });
    lua_setglobal(L, "_rmlui_install_present_hook");

    // --- Install require hook for love.window.setMode and love.graphics.present ---
    luaL_loadstring(L, R"lua(
        do
            local _orig_require = require
            require = function(name)
                local mod = _orig_require(name)
                if name == "love.window" and love and love.window and love.window.setMode then
                    local _orig_setMode = love.window.setMode
                    love.window.setMode = function(w, h, flags)
                        local results = {_orig_setMode(w, h, flags)}
                        if results[1] then
                            local ok, err = pcall(_rmlui_on_window_created)
                            if not ok then
                                print("RmlUi error: " .. tostring(err))
                            end
                        end
                        return table.unpack(results)
                    end
                elseif name == "love.graphics" and love and love.graphics and love.graphics.present then
                    pcall(_rmlui_install_present_hook)
                end
                return mod
            end
        end
    )lua");
    if (lua_pcall(L, 0, 0, 0) != 0) {
        std::cerr << "Error installing require hook: " << lua_tostring(L, -1) << std::endl;
        lua_pop(L, 1);
    }

    // Return the rmlui module table
    lua_newtable(L);
    lua_pushliteral(L, "RmlUi UI overlay for LÖVE");
    lua_setfield(L, -2, "_description");
    lua_pushboolean(L, 1);
    lua_setfield(L, -2, "loaded");

    std::cout << "RmlUi module loaded (hooks installed)." << std::endl;
    return 1;
}

void rmlui_init(lua_State *L) {
    lua_getglobal(L, "package");
    lua_getfield(L, -1, "preload");
    lua_pushcfunction(L, luaopen_rmlui);
    lua_setfield(L, -2, "rmlui");
    lua_pop(L, 2);
    std::cout << "RmlUi preloader registered (package.preload[\"rmlui\"])." << std::endl;
}

// ===========================================================================
// RmlUi class implementation
// ===========================================================================

void RmlUi::Init(int width, int height, lua_State* L) {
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
    // This registers all RmlUi types (Context, Element, Document, Event, etc.)
    // and creates the global `rmlui` table with library-level functions.
    Rml::Lua::Initialise(L);

    // Push our C++-created context to Lua so scripts can use the full RmlUi API.
    Rml::Lua::LuaType<Rml::Context>::push(L, context, false);
    lua_setglobal(L, "rmlui_context");
}

void RmlUi::SetPanelViewport(int w, int h, int offset_x, int offset_y) {
    if (renderer) {
        // panel_y is in LOVE coordinates (top-left origin).
        // OpenGL glViewport uses bottom-left origin, so we must convert:
        // viewport_y = screen_height - panel_top_y - panel_height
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

void RmlUi::SetMouseCursor(const Rml::String& cursor_name) {
    // Cursor change requested - no-op for now
}

// ===========================================================================
// LOVE → RmlUi key mapping
// ===========================================================================

Rml::Input::KeyIdentifier love_key_to_rml(const std::string& key) {
    static const std::unordered_map<std::string, Rml::Input::KeyIdentifier> key_map = {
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

void rmlui_register_utils(lua_State* L) {
    // love_key_to_rml is now registered during require "rmlui" in the preloader.
    // This function is kept for future utility registration that needs the
    // RmlUi Lua API to already exist (i.e. after Rml::Lua::Initialise).
}
