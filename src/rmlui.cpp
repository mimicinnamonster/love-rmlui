#include "rmlui.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Input.h>
#include <chrono>
#include <iostream>
#include <unordered_map>

void RmlUi::Init(int width, int height) {
    screen_height = height;  // store for coordinate conversion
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
    
    // Set the viewport for the renderer
    if (renderer) {
        renderer->SetViewport(width, height);
    }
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

void RmlUi::screen_to_rml(int screen_x, int screen_y, int& rml_x, int& rml_y) {
    rml_x = screen_x - panel_offset_x;
    rml_y = screen_y - panel_offset_y;
}

bool RmlUi::OnMouseMove(int screen_x, int screen_y) {
    if (!context || !renderer) return false;
    int x, y;
    screen_to_rml(screen_x, screen_y, x, y);
    context->ProcessMouseMove(x, y, 0);
    return true;
}

bool RmlUi::OnMouseButtonDown(int screen_x, int screen_y, int button) {
    if (!context || !renderer) return false;
    int x, y;
    screen_to_rml(screen_x, screen_y, x, y);
    context->ProcessMouseMove(x, y, 0);
    context->ProcessMouseButtonDown(button, 0);
    return context->IsMouseInteracting();
}

bool RmlUi::OnMouseButtonUp(int screen_x, int screen_y, int button) {
    if (!context || !renderer) return false;
    int x, y;
    screen_to_rml(screen_x, screen_y, x, y);
    context->ProcessMouseMove(x, y, 0);
    context->ProcessMouseButtonUp(button, 0);
    return context->IsMouseInteracting();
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

void RmlUi::LoadDocument(const std::string& path) {
    if (context) {
        Rml::ElementDocument* doc = context->LoadDocument(path.c_str());
        if (doc) {
            doc->Show();
            
            // Attach click event listener to the button
            auto* btn = doc->GetElementById("hello-btn");
            if (btn) {
                btn->AddEventListener(Rml::EventId::Click, new RmlUiEventListener(), false);
            }
            
            // Process the document tree to resolve fonts, layouts, etc.
            context->Update();
        } else {
            std::cerr << "Failed to load document: " << path << std::endl;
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


// Convert LOVE key string to RmlUi key identifier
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

// rmlui.mouseMoved(x, y) - forward mouse move to RmlUi (screen coordinates, auto-adjusted for panel)
static int l_rmlui_mouse_moved(lua_State *L) {
    int x = (int)luaL_checknumber(L, 1);
    int y = (int)luaL_checknumber(L, 2);
    RmlUi::Get().OnMouseMove(x, y);
    return 0;
}

// rmlui.mousePressed(x, y, button) - forward mouse press to RmlUi
// Returns true if RmlUi consumed the event (mouse is over interactive UI element)
// LOVE button: 1=left, 2=right, 3=middle
static int l_rmlui_mouse_pressed(lua_State *L) {
    int x = (int)luaL_checknumber(L, 1);
    int y = (int)luaL_checknumber(L, 2);
    int button = (int)luaL_checknumber(L, 3);
    int rml_button = button - 1;
    bool consumed = RmlUi::Get().OnMouseButtonDown(x, y, rml_button);
    lua_pushboolean(L, consumed);
    return 1;
}

// rmlui.mouseReleased(x, y, button) - forward mouse release to RmlUi
static int l_rmlui_mouse_released(lua_State *L) {
    int x = (int)luaL_checknumber(L, 1);
    int y = (int)luaL_checknumber(L, 2);
    int button = (int)luaL_checknumber(L, 3);
    int rml_button = button - 1;
    RmlUi::Get().OnMouseButtonUp(x, y, rml_button);
    return 0;
}

// rmlui.wheelMoved(x, y) - forward scroll wheel to RmlUi
static int l_rmlui_wheel_moved(lua_State *L) {
    int x = (int)luaL_checknumber(L, 1);
    int y = (int)luaL_checknumber(L, 2);
    Rml::Context* ctx = RmlUi::Get().GetContext();
    if (ctx) {
        ctx->ProcessMouseWheel(Rml::Vector2f((float)x, (float)y), 0);
    }
    return 0;
}

// rmlui.keyPressed(key, scancode) - forward key press to RmlUi
static int l_rmlui_key_pressed(lua_State *L) {
    const char* key = luaL_checkstring(L, 1);
    Rml::Context* ctx = RmlUi::Get().GetContext();
    if (ctx) {
        Rml::Input::KeyIdentifier key_id = love_key_to_rml(key);
        if (key_id != Rml::Input::KI_UNKNOWN) {
            bool consumed = !ctx->ProcessKeyDown(key_id, 0);
            lua_pushboolean(L, consumed);
            return 1;
        }
    }
    lua_pushboolean(L, false);
    return 1;
}

// rmlui.keyReleased(key, scancode) - forward key release to RmlUi
static int l_rmlui_key_released(lua_State *L) {
    const char* key = luaL_checkstring(L, 1);
    Rml::Context* ctx = RmlUi::Get().GetContext();
    if (ctx) {
        Rml::Input::KeyIdentifier key_id = love_key_to_rml(key);
        if (key_id != Rml::Input::KI_UNKNOWN) {
            ctx->ProcessKeyUp(key_id, 0);
        }
    }
    return 0;
}

// rmlui.textInput(text) - forward text input to RmlUi
static int l_rmlui_text_input(lua_State *L) {
    const char* text = luaL_checkstring(L, 1);
    Rml::Context* ctx = RmlUi::Get().GetContext();
    if (ctx) {
        ctx->ProcessTextInput(Rml::String(text));
    }
    return 0;
}

static const struct luaL_Reg rmlui_funcs[] = {
    {"mouseMoved", l_rmlui_mouse_moved},
    {"mousePressed", l_rmlui_mouse_pressed},
    {"mouseReleased", l_rmlui_mouse_released},
    {"wheelMoved", l_rmlui_wheel_moved},
    {"keyPressed", l_rmlui_key_pressed},
    {"keyReleased", l_rmlui_key_released},
    {"textInput", l_rmlui_text_input},
    {NULL, NULL}
};

extern "C" {
int luaopen_rmlui(lua_State *L) {
    // Create rmlui table with functions
    lua_newtable(L);
    for (int i = 0; rmlui_funcs[i].name != NULL; ++i) {
        lua_pushcfunction(L, rmlui_funcs[i].func);
        lua_setfield(L, -2, rmlui_funcs[i].name);
    }
    
    lua_pushvalue(L, -1); // duplicate so we can return it after lua_setglobal pops
    lua_setglobal(L, "rmlui");
    return 1; // returns the rmlui table
}
}

void rmlui_register(lua_State *L) {
    lua_getglobal(L, "package");
    lua_getfield(L, -1, "preload");
    lua_pushcfunction(L, luaopen_rmlui);
    lua_setfield(L, -2, "rmlui");
    lua_pop(L, 2);
}
