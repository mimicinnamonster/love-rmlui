#include "rmlui.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Input.h>
#include <RmlUi/Lua/Lua.h>
#include <RmlUi/Lua/LuaType.h>
#include <chrono>
#include <iostream>
#include <unordered_map>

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
    // The context is NOT owned by Lua (gc=false); C++ manages its lifetime.
    Rml::Lua::LuaType<Rml::Context>::push(L, context, false);
    lua_setglobal(L, "rmlui_context");
}

void RmlUi::SetPanelViewport(int w, int h, int offset_x, int offset_y) {
    panel_offset_x = offset_x;
    panel_offset_y = offset_y;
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

void RmlUi::Shutdown() {
    if (context) {
        context = nullptr;
    }
    if (renderer) {
        delete renderer;
        renderer = nullptr;
    }
    Rml::Shutdown();
    std::cout << "RmlUi shutdown complete." << std::endl;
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


// Convert LOVE key string to RmlUi key identifier
// Exposed to Lua as love_key_to_rml().
static Rml::Input::KeyIdentifier love_key_to_rml(const std::string& key) {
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

// Lua binding: love_key_to_rml(key_name) → key_identifier (integer)
static int l_love_key_to_rml(lua_State* L) {
    const char* key = luaL_checkstring(L, 1);
    Rml::Input::KeyIdentifier k = love_key_to_rml(key);
    lua_pushinteger(L, (int)k);
    return 1;
}

// Register our C utility functions into the Lua state.
// Called from love_run() after RmlUi init.
void rmlui_register_utils(lua_State* L) {
    lua_pushcfunction(L, l_love_key_to_rml);
    lua_setglobal(L, "love_key_to_rml");
}
