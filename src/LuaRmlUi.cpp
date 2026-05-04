#include <lua.hpp>
#include "RmlUiBridge.h"
#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Element.h>
#include <iostream>

// Global pointer to the current context (for simplicity)
static Rml::Context* g_context = nullptr;

// Helper to get the context
static Rml::Context* get_context() {
    if (!g_context) {
        g_context = RmlUiBridge::Get().GetContext();
    }
    return g_context;
}

// rmlui.init(width, height, assetsPath)
static int l_rmlui_init(lua_State *L) {
    int width = (int)luaL_checknumber(L, 1);
    int height = (int)luaL_checknumber(L, 2);
    const char* assets = luaL_checkstring(L, 3);
    RmlUiBridge::Get().Init(width, height, assets);
    g_context = RmlUiBridge::Get().GetContext();
    std::cout << "[Lua] RmlUi initialized with context" << std::endl;
    return 0;
}

// rmlui.update()
static int l_rmlui_update(lua_State *L) {
    RmlUiBridge::Get().Update(0.016f); // ~60fps
    return 0;
}

// rmlui.render()
static int l_rmlui_render(lua_State *L) {
    RmlUiBridge::Get().Render();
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
        // Push the document pointer as light userdata
        lua_pushlightuserdata(L, (void*)doc);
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
        lua_pushlightuserdata(L, (void*)doc);
        return 1;
    }
    
    lua_pushnil(L);
    return 1;
}

// document:show()
static int l_document_show(lua_State *L) {
    Rml::ElementDocument* doc = (Rml::ElementDocument*)lua_touserdata(L, 1);
    if (doc) {
        doc->Show();
    }
    return 0;
}

// document:hide()
static int l_document_hide(lua_State *L) {
    Rml::ElementDocument* doc = (Rml::ElementDocument*)lua_touserdata(L, 1);
    if (doc) {
        doc->Hide();
    }
    return 0;
}

// document:createElement(tagName) - creates a new element like 'div', 'button', etc.
static int l_document_create_element(lua_State *L) {
    Rml::ElementDocument* doc = (Rml::ElementDocument*)lua_touserdata(L, 1);
    const char* tag = luaL_checkstring(L, 2);
    
    if (!doc) {
        lua_pushnil(L);
        return 1;
    }
    
    Rml::ElementPtr elem = doc->CreateElement(tag);
    Rml::Element* elemPtr = elem.get();
    
    // We need to release ownership so the element lives on
    elem.release();
    
    if (elemPtr) {
        lua_pushlightuserdata(L, (void*)elemPtr);
        return 1;
    }
    
    lua_pushnil(L);
    return 1;
}

// document:createTextNode(text) - creates a text node
static int l_document_create_text_node(lua_State *L) {
    Rml::ElementDocument* doc = (Rml::ElementDocument*)lua_touserdata(L, 1);
    const char* text = luaL_checkstring(L, 2);
    
    if (!doc) {
        lua_pushnil(L);
        return 1;
    }
    
    Rml::ElementPtr textNode = doc->CreateTextNode(text);
    Rml::Element* textNodePtr = textNode.get();
    
    textNode.release();
    
    if (textNodePtr) {
        lua_pushlightuserdata(L, (void*)textNodePtr);
        return 1;
    }
    
    lua_pushnil(L);
    return 1;
}

// element:appendChild(childElement)
static int l_element_append_child(lua_State *L) {
    Rml::Element* parent = (Rml::Element*)lua_touserdata(L, 1);
    Rml::Element* child = (Rml::Element*)lua_touserdata(L, 2);
    
    if (parent && child) {
        // Move the child into the parent
        Rml::ElementPtr childPtr(child);
        parent->AppendChild(std::move(childPtr));
    }
    return 0;
}

// element:setProperty(property, value) - e.g., "display", "inline-block"
static int l_element_set_property(lua_State *L) {
    Rml::Element* elem = (Rml::Element*)lua_touserdata(L, 1);
    const char* prop = luaL_checkstring(L, 2);
    const char* value = luaL_checkstring(L, 3);
    
    if (elem) {
        elem->SetProperty(prop, value);
    }
    return 0;
}

// element:setAttribute(attr, value)
static int l_element_set_attribute(lua_State *L) {
    Rml::Element* elem = (Rml::Element*)lua_touserdata(L, 1);
    const char* attr = luaL_checkstring(L, 2);
    const char* value = luaL_checkstring(L, 3);
    
    if (elem) {
        elem->SetAttribute(attr, value);
    }
    return 0;
}

// element:setInnerRML(content)
static int l_element_set_inner_rml(lua_State *L) {
    Rml::Element* elem = (Rml::Element*)lua_touserdata(L, 1);
    const char* content = luaL_checkstring(L, 2);
    
    if (elem) {
        elem->SetInnerRML(content);
    }
    return 0;
}

// element:getFirstChild()
static int l_element_get_first_child(lua_State *L) {
    Rml::Element* elem = (Rml::Element*)lua_touserdata(L, 1);
    
    if (elem) {
        Rml::Element* first = elem->GetFirstChild();
        if (first) {
            lua_pushlightuserdata(L, (void*)first);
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
    lua_newtable(L);
    for (int i = 0; document_methods[i].name != NULL; ++i) {
        lua_pushcfunction(L, document_methods[i].func);
        lua_setfield(L, -2, document_methods[i].name);
    }
    lua_pushstring(L, "__index");
    lua_pushvalue(L, -2);
    lua_settable(L, -4); // document_mt.__index = document_mt
    lua_setmetatable(L, -2);
    
    // Create Element metatable
    lua_newtable(L);
    for (int i = 0; element_methods[i].name != NULL; ++i) {
        lua_pushcfunction(L, element_methods[i].func);
        lua_setfield(L, -2, element_methods[i].name);
    }
    lua_pushstring(L, "__index");
    lua_pushvalue(L, -2);
    lua_settable(L, -4); // element_mt.__index = element_mt
    
    // Store Element metatable in registry for later use
    lua_pushlightuserdata(L, (void*)0x524D4C55); // "RMLU" magic
    lua_pushvalue(L, -2);
    lua_settable(L, LUA_REGISTRYINDEX);
    
    // Set Document metatable
    lua_newtable(L);
    for (int i = 0; document_methods[i].name != NULL; ++i) {
        lua_pushcfunction(L, document_methods[i].func);
        lua_setfield(L, -2, document_methods[i].name);
    }
    lua_pushstring(L, "__index");
    lua_pushvalue(L, -2);
    lua_settable(L, -4);
    
    // Store Document metatable in registry
    lua_pushlightuserdata(L, (void*)0x524D4C44); // "RMLD" magic
    lua_pushvalue(L, -2);
    lua_settable(L, LUA_REGISTRYINDEX);
    
    lua_pop(L, 2); // Pop the metatables
    
    lua_setglobal(L, "rmlui");
    std::cout << "[Lua] rmlui module registered" << std::endl;
    return 1;
}
}