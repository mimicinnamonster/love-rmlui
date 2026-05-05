#include "rmlui.h"
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Element.h>
#include <chrono>
#include <iostream>

void RmlUi::Init(int width, int height, const std::string& assetsDir) {
    // Note: Full FileInterface is skipped for this minimal test.
    // LÖVE has already loaded the OpenGL functions, so RmlGL3::Initialize should find them

    std::cout << "Step 1: Initialize RmlUi GL3 (GL functions should already be loaded by LÖVE)..." << std::endl;
    Rml::String init_message;
    if (!RmlGL3::Initialize(&init_message)) {
        std::cerr << "Failed to initialize GL: " << init_message << std::endl;
        return;
    }
    std::cout << "GL initialized: " << init_message << std::endl;

    std::cout << "Step 2: Create GL3 Renderer..." << std::endl;
    std::cout << "  About to call new RenderInterface_GL3()..." << std::endl;
    renderer = new RenderInterface_GL3();
    std::cout << "  Renderer created, checking validity..." << std::endl;
    if (renderer) {
        bool valid = (bool)*renderer;
        std::cout << "  Renderer valid: " << (valid ? "yes" : "no") << std::endl;
    }
    std::cout << "Step 2 complete." << std::endl;
    Rml::SetRenderInterface(renderer);

    std::cout << "Step 3: Set System Interface..." << std::endl;
    Rml::SetSystemInterface(this);
    std::cout << "System Interface set." << std::endl;

    std::cout << "Step 4: Initialise RmlUi..." << std::endl;
    Rml::Initialise();
    std::cout << "RmlUi Initialise done." << std::endl;

    std::cout << "Step 5: Create Context..." << std::endl;
    context = Rml::CreateContext("main", Rml::Vector2i(width, height));
    std::cout << "Context created." << std::endl;
    
    // Set the viewport for the renderer
    if (renderer) {
        renderer->SetViewport(width, height);
    }
    
    std::cout << "RmlUi initialized with assets from: " << assetsDir << std::endl;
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
            std::cout << "Loaded document: " << path << std::endl;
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
    // In a full integration, we'd call love.mouse.set_cursor()
    // For now, we just log it.
    std::cout << "RmlUi requested cursor change to: " << cursor_name << std::endl;
}


// Global pointer to the current context (for simplicity)
static Rml::Context* g_context = nullptr;

// Helper to get the context
static Rml::Context* get_context() {
    if (!g_context) {
        g_context = RmlUi::Get().GetContext();
    }
    return g_context;
}

// rmlui.init(width, height, assetsPath)
static int l_rmlui_init(lua_State *L) {
    int width = (int)luaL_checknumber(L, 1);
    int height = (int)luaL_checknumber(L, 2);
    const char* assets = luaL_checkstring(L, 3);
    RmlUi::Get().Init(width, height, assets);
    g_context = RmlUi::Get().GetContext();
    std::cout << "[Lua] RmlUi initialized with context" << std::endl;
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

// rmlui.createDocument() - creates a new empty document
static int l_rmlui_create_document(lua_State *L) {
    Rml::Context* ctx = get_context();
    if (!ctx) {
        lua_pushnil(L);
        return 1;
    }
    
    Rml::ElementDocument* doc = ctx->CreateDocument("body");
    if (doc) {
        // Create full userdata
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
    Rml::Context* ctx = get_context();
    if (!ctx) {
        lua_pushnil(L);
        return 1;
    }
    
    Rml::ElementDocument* doc = ctx->LoadDocument(path);
    if (doc) {
        // Create full userdata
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

// document:createElement(tagName) - creates a new element like 'div', 'button', etc.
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
    
    // Release ownership to RmlUi context
    elem.release();
    
    if (elemPtr) {
        // Create full userdata
        Rml::Element** ud_elem = (Rml::Element**)lua_newuserdata(L, sizeof(Rml::Element*));
        *ud_elem = elemPtr;
        luaL_getmetatable(L, "RmlElement");
        lua_setmetatable(L, -2);
        return 1;
    }
    
    lua_pushnil(L);
    return 1;
}

// document:createTextNode(text) - creates a text node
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
        // Create full userdata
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
        // Move the child into the parent
        Rml::ElementPtr childPtr(child);
        parent->AppendChild(std::move(childPtr));
    }
    return 0;
}

// element:setProperty(property, value) - e.g., "display", "inline-block"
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
            // Create full userdata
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
    
    lua_setglobal(L, "rmlui");
    std::cout << "[Lua] rmlui module registered" << std::endl;
    return 1;
}
}

void rmlui_register(lua_State *L) {
    lua_getglobal(L, "package");
    lua_getfield(L, -1, "preload");
    lua_pushcfunction(L, luaopen_rmlui);
    lua_setfield(L, -2, "rmlui");
    lua_pop(L, 2);

    std::cout << "RmlUi registered." << std::endl;
}
