#pragma once

#include <RmlUi/Core.h>
#include "RmlUi_Renderer_GL3.h"

extern "C" {
    #include <lua.h>
    #include <lualib.h>
    #include <lauxlib.h>
}

#include <memory>
#include <string>
#include <iostream>

class RmlUi : public Rml::SystemInterface {
public:
    static RmlUi& Get() {
        static RmlUi instance;
        return instance;
    }

    void Init(int width, int height, lua_State* L);
    void Shutdown();
    void Update(float dt);
    void Render();
    void SetPanelViewport(int w, int h, int offset_x, int offset_y);

    // SystemInterface overrides
    double GetElapsedTime() override;
    void SetMouseCursor(const Rml::String& cursor_name) override;

    Rml::Context* GetContext() { return context; }

private:
    RmlUi() = default;
    ~RmlUi() = default;

    Rml::Context* context = nullptr;
    RenderInterface_GL3* renderer = nullptr;
    int panel_offset_x = 0;
    int panel_offset_y = 0;
    int screen_height = 600;
};

// Register C utility functions into the Lua state (called from love_run).
void rmlui_register_utils(lua_State* L);
