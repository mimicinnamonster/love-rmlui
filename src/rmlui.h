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

class RmlUi : public Rml::SystemInterface {
public:
    static RmlUi& Get() {
        static RmlUi instance;
        return instance;
    }

    void Init(int width, int height, const std::string& assetsDir);
    void Shutdown();
    void Update(float dt);
    void Render();
    void LoadDocument(const std::string& path);

    // SystemInterface overrides
    double GetElapsedTime() override;
    void SetMouseCursor(const Rml::String& cursor_name) override;

    Rml::Context* GetContext() { return context; }
    RenderInterface_GL3* GetRenderer() { return renderer; }

private:
    RmlUi() = default;
    ~RmlUi() = default;

    Rml::Context* context = nullptr;
    RenderInterface_GL3* renderer = nullptr;
};

void rmlui_register(lua_State *L);