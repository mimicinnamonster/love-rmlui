#include "rmlui.h"

// Include LOVE's GL function pointers for VAO/program save/restore
#include "glad.hpp"
#include "gladfuncs.hpp"
using namespace glad;

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/Input.h>
#include <chrono>
#include <iostream>
#include <unordered_map>

void RmlUi::Init(int width, int height, const std::string& assetsDir) {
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

bool RmlUi::IsMouseOverInteractive() {
    return context ? context->IsMouseInteracting() : false;
}

bool RmlUi::WantsKeyboard() {
    return context ? context->IsMouseInteracting() : false;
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
        // Save LOVE's GL state before RmlUi modifies it
        GLint saved_vao = 0;
        glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &saved_vao);
        GLint saved_program = 0;
        glGetIntegerv(GL_CURRENT_PROGRAM, &saved_program);
        GLint saved_fbo = 0;
        glGetIntegerv(GL_FRAMEBUFFER_BINDING, &saved_fbo);
        GLint saved_read_fbo = 0;
        glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &saved_read_fbo);
        GLint saved_draw_fbo = 0;
        glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &saved_draw_fbo);
        
        // Flush any stale GL errors left by LOVE
        while (glGetError() != GL_NO_ERROR) {}
        
        renderer->BeginFrame();
        context->Render();
        renderer->EndFrame();
        
        // Restore LOVE's GL state
        glBindVertexArray((GLuint)saved_vao);
        glUseProgram((GLuint)saved_program);
        glBindFramebuffer(GL_FRAMEBUFFER, (GLuint)saved_fbo);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)saved_read_fbo);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)saved_draw_fbo);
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

// rmlui.init(width, height, assetsPath)
static int l_rmlui_init(lua_State *L) {
    int width = (int)luaL_checknumber(L, 1);
    int height = (int)luaL_checknumber(L, 2);
    const char* assets = luaL_checkstring(L, 3);
    RmlUi::Get().Init(width, height, assets);
    return 0;
}

// rmlui.update()
static int l_rmlui_update(lua_State *L) {
    RmlUi::Get().Update(0.016f); // ~60fps
    return 0;
}

// rmlui.render()
static int l_rmlui_render(lua_State *L) {
    RmlUi::Get().Render();
    return 0;
}

// rmlui.isMouseInteracting() - returns true if mouse is over interactive RmlUi element
static int l_rmlui_is_mouse_interacting(lua_State *L) {
    lua_pushboolean(L, RmlUi::Get().IsMouseOverInteractive());
    return 1;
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

// rmlui.createDocument() - creates a new empty document
static int l_rmlui_create_document(lua_State *L) {
    Rml::Context* ctx = RmlUi::Get().GetContext();
    if (!ctx) {
        lua_pushnil(L);
        return 1;
    }
    
    Rml::ElementDocument* doc = ctx->CreateDocument("body");
    if (doc) {
        Rml::ElementDocument** ud = (Rml::ElementDocument**)lua_newuserdata(L, sizeof(Rml::ElementDocument*));
        *ud = doc;
        luaL_getmetatable(L, "RmlDocument");
        lua_setmetatable(L, -2);
        return 1;
    }
    
    lua_pushnil(L);
    return 1;
}

// rmlui.loadDocument(path) - loads a document from RML file
static int l_rmlui_load_document(lua_State *L) {
    const char* path = luaL_checkstring(L, 1);
    Rml::Context* ctx = RmlUi::Get().GetContext();
    if (!ctx) {
        lua_pushnil(L);
        return 1;
    }
    
    Rml::ElementDocument* doc = ctx->LoadDocument(path);
    if (doc) {
        Rml::ElementDocument** ud = (Rml::ElementDocument**)lua_newuserdata(L, sizeof(Rml::ElementDocument*));
        *ud = doc;
        luaL_getmetatable(L, "RmlDocument");
        lua_setmetatable(L, -2);
        return 1;
    }
    
    lua_pushnil(L);
    return 1;
}

// document:show()
static int l_document_show(lua_State *L) {
    Rml::ElementDocument** ud = (Rml::ElementDocument**)luaL_checkudata(L, 1, "RmlDocument");
    Rml::ElementDocument* doc = *ud;
    if (doc) {
        doc->Show();
    }
    return 0;
}

// document:hide()
static int l_document_hide(lua_State *L) {
    Rml::ElementDocument** ud = (Rml::ElementDocument**)luaL_checkudata(L, 1, "RmlDocument");
    Rml::ElementDocument* doc = *ud;
    if (doc) {
        doc->Hide();
    }
    return 0;
}

// document:createElement(tagName)
static int l_document_create_element(lua_State *L) {
    Rml::ElementDocument** ud_doc = (Rml::ElementDocument**)luaL_checkudata(L, 1, "RmlDocument");
    Rml::ElementDocument* doc = *ud_doc;
    const char* tag = luaL_checkstring(L, 2);
    
    if (!doc) {
        lua_pushnil(L);
        return 1;
    }
    
    Rml::ElementPtr elem = doc->CreateElement(tag);
    Rml::Element* elemPtr = elem.get();
    elem.release();
    
    if (elemPtr) {
        Rml::Element** ud_elem = (Rml::Element**)lua_newuserdata(L, sizeof(Rml::Element*));
        *ud_elem = elemPtr;
        luaL_getmetatable(L, "RmlElement");
        lua_setmetatable(L, -2);
        return 1;
    }
    
    lua_pushnil(L);
    return 1;
}

// document:createTextNode(text)
static int l_document_create_text_node(lua_State *L) {
    Rml::ElementDocument** ud_doc = (Rml::ElementDocument**)luaL_checkudata(L, 1, "RmlDocument");
    Rml::ElementDocument* doc = *ud_doc;
    const char* text = luaL_checkstring(L, 2);
    
    if (!doc) {
        lua_pushnil(L);
        return 1;
    }
    
    Rml::ElementPtr textNode = doc->CreateTextNode(text);
    Rml::Element* textNodePtr = textNode.get();
    textNode.release();
    
    if (textNodePtr) {
        Rml::Element** ud_elem = (Rml::Element**)lua_newuserdata(L, sizeof(Rml::Element*));
        *ud_elem = textNodePtr;
        luaL_getmetatable(L, "RmlElement");
        lua_setmetatable(L, -2);
        return 1;
    }
    
    lua_pushnil(L);
    return 1;
}

// element:appendChild(childElement)
static int l_element_append_child(lua_State *L) {
    Rml::Element** ud_parent = (Rml::Element**)luaL_checkudata(L, 1, "RmlElement");
    Rml::Element** ud_child = (Rml::Element**)luaL_checkudata(L, 2, "RmlElement");
    
    Rml::Element* parent = *ud_parent;
    Rml::Element* child = *ud_child;
    
    if (parent && child) {
        Rml::ElementPtr childPtr(child);
        parent->AppendChild(std::move(childPtr));
    }
    return 0;
}

// element:setProperty(property, value)
static int l_element_set_property(lua_State *L) {
    Rml::Element** ud = (Rml::Element**)luaL_checkudata(L, 1, "RmlElement");
    Rml::Element* elem = *ud;
    const char* prop = luaL_checkstring(L, 2);
    const char* value = luaL_checkstring(L, 3);
    
    if (elem) {
        elem->SetProperty(prop, value);
    }
    return 0;
}

// element:setAttribute(attr, value)
static int l_element_set_attribute(lua_State *L) {
    Rml::Element** ud = (Rml::Element**)luaL_checkudata(L, 1, "RmlElement");
    Rml::Element* elem = *ud;
    const char* attr = luaL_checkstring(L, 2);
    const char* value = luaL_checkstring(L, 3);
    
    if (elem) {
        elem->SetAttribute(attr, value);
    }
    return 0;
}

// element:setInnerRML(content)
static int l_element_set_inner_rml(lua_State *L) {
    Rml::Element** ud = (Rml::Element**)luaL_checkudata(L, 1, "RmlElement");
    Rml::Element* elem = *ud;
    const char* content = luaL_checkstring(L, 2);
    
    if (elem) {
        elem->SetInnerRML(content);
    }
    return 0;
}

// element:getFirstChild()
static int l_element_get_first_child(lua_State *L) {
    Rml::Element** ud = (Rml::Element**)luaL_checkudata(L, 1, "RmlElement");
    Rml::Element* elem = *ud;
    
    if (elem) {
        Rml::Element* first = elem->GetFirstChild();
        if (first) {
            Rml::Element** ud_first = (Rml::Element**)lua_newuserdata(L, sizeof(Rml::Element*));
            *ud_first = first;
            luaL_getmetatable(L, "RmlElement");
            lua_setmetatable(L, -2);
            return 1;
        }
    }
    
    lua_pushnil(L);
    return 1;
}

// rmlui.beginFrame()
static int l_rmlui_begin_frame(lua_State *L) {
    return 0;
}

// rmlui.endFrame()
static int l_rmlui_end_frame(lua_State *L) {
    return 0;
}

static const struct luaL_Reg rmlui_funcs[] = {
    {"init", l_rmlui_init},
    {"update", l_rmlui_update},
    {"render", l_rmlui_render},
    {"isMouseInteracting", l_rmlui_is_mouse_interacting},
    {"mouseMoved", l_rmlui_mouse_moved},
    {"mousePressed", l_rmlui_mouse_pressed},
    {"mouseReleased", l_rmlui_mouse_released},
    {"wheelMoved", l_rmlui_wheel_moved},
    {"keyPressed", l_rmlui_key_pressed},
    {"keyReleased", l_rmlui_key_released},
    {"textInput", l_rmlui_text_input},
    {"createDocument", l_rmlui_create_document},
    {"loadDocument", l_rmlui_load_document},
    {"beginFrame", l_rmlui_begin_frame},
    {"endFrame", l_rmlui_end_frame},
    {NULL, NULL}
};

static const struct luaL_Reg document_methods[] = {
    {"show", l_document_show},
    {"hide", l_document_hide},
    {"createElement", l_document_create_element},
    {"createTextNode", l_document_create_text_node},
    {NULL, NULL}
};

static const struct luaL_Reg element_methods[] = {
    {"appendChild", l_element_append_child},
    {"setProperty", l_element_set_property},
    {"setAttribute", l_element_set_attribute},
    {"setInnerRML", l_element_set_inner_rml},
    {"getFirstChild", l_element_get_first_child},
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
    
    // Create Document metatable
    luaL_newmetatable(L, "RmlDocument");
    lua_newtable(L);
    for (int i = 0; document_methods[i].name != NULL; ++i) {
        lua_pushcfunction(L, document_methods[i].func);
        lua_setfield(L, -2, document_methods[i].name);
    }
    // Add element methods to document too (inheritance)
    for (int i = 0; element_methods[i].name != NULL; ++i) {
        lua_pushcfunction(L, element_methods[i].func);
        lua_setfield(L, -2, element_methods[i].name);
    }
    lua_pushstring(L, "__index");
    lua_pushvalue(L, -2);
    lua_settable(L, -3);
    lua_setfield(L, -2, "__index");
    lua_pop(L, 1);

    // Create Element metatable
    luaL_newmetatable(L, "RmlElement");
    lua_newtable(L);
    for (int i = 0; element_methods[i].name != NULL; ++i) {
        lua_pushcfunction(L, element_methods[i].func);
        lua_setfield(L, -2, element_methods[i].name);
    }
    lua_pushstring(L, "__index");
    lua_pushvalue(L, -2);
    lua_settable(L, -3);
    lua_setfield(L, -2, "__index");
    lua_pop(L, 1);
    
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
