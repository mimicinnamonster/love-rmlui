#include <lua.hpp>
#include <iostream>
#include "RmlUiBridge.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_video.h>
#include <SDL3/SDL_opengl.h>

// LÖVE symbols
extern "C" {
    int luaopen_love(lua_State *L);
}

// Our RmlUi module
extern "C" {
    int luaopen_rmlui(lua_State *L);
}

int main(int argc, char **argv) {
    std::cout << "Hosting LÖVE + RmlUi (Non-JIT)..." << std::endl;

    // 1. Initialize SDL3 with OpenGL
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_GAMEPAD)) {
        std::cerr << "SDL_Init failed: " << SDL_GetError() << std::endl;
        return 1;
    }

    // 2. Create Window and OpenGL Context
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);

    SDL_Window* window = SDL_CreateWindow(
        "RmlUi + LÖVE Integration Test",
        1024, 768,
        SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE
    );
    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED);

    if (!window) {
        std::cerr << "Failed to create window: " << SDL_GetError() << std::endl;
        SDL_Quit();
        return 1;
    }

    SDL_GLContext gl_context = SDL_GL_CreateContext(window);
    if (!gl_context) {
        std::cerr << "Failed to create GL context: " << SDL_GetError() << std::endl;
        SDL_DestroyWindow(window);
        SDL_Quit();
        return 1;
    }

    SDL_GL_MakeCurrent(window, gl_context);

    // Setup basic GL states
    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);

    std::cout << "Window and OpenGL 3.3 context created." << std::endl;

    // 3. Initialize RmlUi using the Bridge
    std::cout << "Initializing RmlUi Bridge..." << std::endl;
    RmlUiBridge::Get().Init(1024, 768, "./assets/");
    
    // Load a document from file instead of creating programmatically
    std::cout << "Loading document from file..." << std::endl;
    RmlUiBridge::Get().LoadDocument("./assets/index.rml");
    
    Rml::Context* ctx = RmlUiBridge::Get().GetContext();

    // 4. Initialize Lua
    lua_State *L = luaL_newstate();
    luaL_openlibs(L);

    // Register LÖVE
    lua_getglobal(L, "package");
    lua_getfield(L, -1, "preload");
    lua_pushcfunction(L, luaopen_love);
    lua_setfield(L, -2, "love");
    lua_pop(L, 2);

    // Register RmlUi
    lua_getglobal(L, "package");
    lua_getfield(L, -1, "preload");
    lua_pushcfunction(L, luaopen_rmlui);
    lua_setfield(L, -2, "rmlui");
    lua_pop(L, 2);

    std::cout << "LÖVE and RmlUi modules registered in Lua." << std::endl;

    // Main Loop
    bool running = true;
    SDL_Event event;
    while (running) {
        while (SDL_PollEvent(&event)) {
            if (event.type == SDL_EVENT_QUIT || 
               (event.type == SDL_EVENT_KEY_DOWN && event.key.key == SDLK_ESCAPE)) {
                running = false;
            }
            
            // Pass events to RMLUi
            if (ctx) {
                if (event.type == SDL_EVENT_MOUSE_MOTION) {
                    ctx->ProcessMouseMove(event.motion.x, event.motion.y, 0);
                } else if (event.type == SDL_EVENT_MOUSE_BUTTON_DOWN) {
                    ctx->ProcessMouseButtonDown(0, 0);
                } else if (event.type == SDL_EVENT_MOUSE_BUTTON_UP) {
                    ctx->ProcessMouseButtonUp(0, 0);
                }
            }
        }

        // Update RMLUi
        if (ctx) {
            ctx->Update();
        }

        // Clear background
        glClearColor(0.1f, 0.1f, 0.15f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT);

        // Render RMLUi
        if (ctx) {
            RmlUiBridge::Get().Render();
        }

        SDL_GL_SwapWindow(window);
        SDL_Delay(16);
    }

    std::cout << "Shutting down..." << std::endl;
    
    Rml::Shutdown();
    
    SDL_GL_DestroyContext(gl_context);
    SDL_DestroyWindow(window);
    SDL_Quit();

    return 0;
}