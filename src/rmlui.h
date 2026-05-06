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

// Simple event listener for button clicks
class RmlUiEventListener : public Rml::EventListener {
public:
    void ProcessEvent(Rml::Event& event) override {
        if (event == Rml::EventId::Click) {
            auto* target = event.GetTargetElement();
            if (target) {
                Rml::String id = target->GetId();
                Rml::String text = target->GetAttribute<Rml::String>("text", "");
                
                // Update the status text element
                auto* doc = target->GetOwnerDocument();
                if (doc) {
                    auto* status = doc->GetElementById("status");
                    if (status) {
                        status->SetInnerRML("👋 hello from RmlUi!");
                    }
                }
            }
        }
    }
};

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
    void SetPanelViewport(int w, int h, int offset_x, int offset_y);

    // Input helpers with coordinate adjustment
    bool OnMouseMove(int screen_x, int screen_y);
    bool OnMouseButtonDown(int screen_x, int screen_y, int button);
    bool OnMouseButtonUp(int screen_x, int screen_y, int button);
    bool IsMouseOverInteractive();
    bool WantsKeyboard();

    // SystemInterface overrides
    double GetElapsedTime() override;
    void SetMouseCursor(const Rml::String& cursor_name) override;

    Rml::Context* GetContext() { return context; }
    RenderInterface_GL3* GetRenderer() { return renderer; }
    int GetPanelOffsetX() { return panel_offset_x; }
    int GetPanelOffsetY() { return panel_offset_y; }

private:
    RmlUi() = default;
    ~RmlUi() = default;

    void screen_to_rml(int screen_x, int screen_y, int& rml_x, int& rml_y);

    Rml::Context* context = nullptr;
    RenderInterface_GL3* renderer = nullptr;
    int panel_offset_x = 0;
    int panel_offset_y = 0;
    int screen_height = 600;
};

void rmlui_register(lua_State *L);
