#pragma once

#include <RmlUi/Core.h>
#include "RmlUi_Renderer_GL3.h"
#include <memory>
#include <string>

class RmlUiBridge : public Rml::SystemInterface {
public:
    static RmlUiBridge& Get() {
        static RmlUiBridge instance;
        return instance;
    }

    void Init(int width, int height, const std::string& assetsDir);
    void Update(float dt);
    void Render();
    void LoadDocument(const std::string& path);

    // SystemInterface overrides
    double GetElapsedTime() override;
    void SetMouseCursor(const Rml::String& cursor_name) override;

    Rml::Context* GetContext() { return context; }
    RenderInterface_GL3* GetRenderer() { return renderer; }

private:
    RmlUiBridge() = default;
    ~RmlUiBridge() = default;

    Rml::Context* context = nullptr;
    RenderInterface_GL3* renderer = nullptr;
};
