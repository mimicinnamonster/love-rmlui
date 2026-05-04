#include "RmlUiBridge.h"
#include <chrono>
#include <iostream>

void RmlUiBridge::Init(int width, int height, const std::string& assetsDir) {
    // Note: Full FileInterface is skipped for this minimal test.
    // Rml::SetFileInterface(...);

    // First, initialize GLAD/RMLUI GL functions (must be called after GL context is current)
    std::cout << "Step 1: Initialize GL functions..." << std::endl;
    Rml::String init_message;
    if (!RmlGL3::Initialize(&init_message)) {
        std::cerr << "Failed to initialize GL: " << init_message << std::endl;
        return;
    }
    std::cout << "GL initialized: " << init_message << std::endl;

    std::cout << "Step 2: Create GL3 Renderer..." << std::endl;
    renderer = new RenderInterface_GL3();
    std::cout << "Renderer created." << std::endl;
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
    
    std::cout << "RmlUi Bridge initialized with assets from: " << assetsDir << std::endl;
}

void RmlUiBridge::LoadDocument(const std::string& path) {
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

void RmlUiBridge::Update(float dt) {
    if (context) {
        context->Update();
    }
}

void RmlUiBridge::Render() {
    if (context && renderer) {
        renderer->BeginFrame();
        context->Render();
        renderer->EndFrame();
    }
}

double RmlUiBridge::GetElapsedTime() {
    static auto start_time = std::chrono::high_resolution_clock::now();
    auto now = std::chrono::high_resolution_clock::now();
    std::chrono::duration<double> elapsed = now - start_time;
    return elapsed.count();
}

void RmlUiBridge::SetMouseCursor(const Rml::String& cursor_name) {
    // In a full integration, we'd call love.mouse.set_cursor()
    // For now, we just log it.
    std::cout << "RmlUi requested cursor change to: " << cursor_name << std::endl;
}
