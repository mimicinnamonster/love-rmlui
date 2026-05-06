#include "love.h"
#include <iostream>
#include <SDL3/SDL.h>

// Disable LÖVE's deprecation output to prevent Deprecations::draw from crashing
#include <common/deprecation.h>

#include "graphics/Graphics.h"

// Only needed for glFinish(), provided by the macOS OpenGL framework.
// glFinish is deprecated on macOS 10.14+ but still required here because the
// Metal translation layer gives each GL context an independent command queue.
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>

static int love_preload(lua_State *L, lua_CFunction f, const char *name) {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_AUDIO | SDL_INIT_EVENTS)) {
        std::cerr << "SDL_Init Error: " << SDL_GetError() << std::endl;
        return -1;
    }

    lua_getglobal(L, "package");
    lua_getfield(L, -1, "preload");
    lua_pushcfunction(L, f);
    lua_setfield(L, -2, name);
    lua_pop(L, 2);
    return 0;
}

static love::Variant restartvalue;

void love_register(lua_State *L) {
    love_preload(L, luaopen_love, "love");
    std::cout << "LOVE modules preloaded." << std::endl;
}

// Separate OpenGL context for RmlUi so it never corrupts LÖVE's GL state.
// Both contexts are on the same SDL window and share FBO 0 (system backbuffer).
// Each context has its own complete GL state machine, so no GL state save/restore
// is needed when switching between them.
static SDL_Window *g_window = nullptr;
static SDL_GLContext g_love_gl_context = nullptr;
static SDL_GLContext g_rmlui_gl_context = nullptr;

// Render RmlUi in its own context. LÖVE's context is current on entry and exit.
// RmlUi renders its overlay onto FBO 0 (system backbuffer), compositing on top
// of whatever LÖVE has already drawn this frame.
//
// On macOS, OpenGL is implemented via a Metal translation layer where each GL
// context maps to an independent Metal command queue. GPU execution order
// across queues is undefined without explicit synchronization, so we use
// glFinish() before each context switch to guarantee correct compositing.
static void rmlui_render_frame() {
    try {
        // Ensure all of LÖVE's rendering commands (flushBatchedDraws) have
        // completed on the GPU before RmlUi starts rendering on top.
        glFinish();
        
        // Switch to RmlUi's context
        SDL_GL_MakeCurrent(g_window, g_rmlui_gl_context);
        
        RmlUi::Get().Update(0.016f);
        RmlUi::Get().Render();
        
        // Ensure RmlUi's overlay rendering is complete before we present
        // (the swap happens in LÖVE's context, another Metal queue).
        glFinish();
        
        // Switch back to LÖVE's context for the swap
        SDL_GL_MakeCurrent(g_window, g_love_gl_context);
    } catch (const std::exception &e) {
        std::cerr << "Exception in rmlui_render_frame: " << e.what() << std::endl;
    } catch (...) {
        std::cerr << "Exception in rmlui_render_frame" << std::endl;
    }
}

// Present hook: flush LÖVE's batched draws → RmlUi in its own context →
// LÖVE's original present (endPass + swap). Single swap = no flicker.
static void install_present_hook(lua_State *L) {
    lua_getglobal(L, "love");
    lua_getfield(L, -1, "graphics");
    
    if (lua_istable(L, -1)) {
        lua_getfield(L, -1, "present");
        if (lua_isfunction(L, -1)) {
            // Save original present
            lua_pushvalue(L, -1);
            lua_setfield(L, -3, "_orig_present");
            lua_pop(L, 1);
            
            // Present hook
            lua_pushcfunction(L, [](lua_State *L_) -> int {
                auto *gfx = love::Module::getInstance<love::graphics::Graphics>(love::Module::M_GRAPHICS);
                if (gfx) gfx->flushBatchedDraws();
                
                rmlui_render_frame();
                
                lua_getglobal(L_, "love");
                lua_getfield(L_, -1, "graphics");
                lua_getfield(L_, -1, "_orig_present");
                if (lua_isfunction(L_, -1)) {
                    lua_call(L_, 0, 0);
                } else {
                    lua_pop(L_, 1);
                }
                lua_pop(L_, 2);
                
                return 0;
            });
            lua_setfield(L, -2, "present");
        }
    }
    lua_pop(L, 2);
    std::cout << "Present hook installed (separate GL contexts)." << std::endl;
}

// Forward input events to RmlUi before dispatching to original LÖVE handlers.
// Uses RmlUi's built-in Lua API (rmlui_context global, set up in RmlUi::Init).
static void install_input_wrappers(lua_State *L) {
    lua_getglobal(L, "love");
    
    std::string handler_hook_code = R"rml(
        local _orig = {}
        local h = love.handlers
        if h then
            for k, v in pairs(h) do _orig[k] = v end
            
            h.mousepressed = function(x, y, b, t, c)
                local ok, err = pcall(function()
                    local rx = math.floor(x - rmlui_panel_offset_x + 0.5)
                    local ry = math.floor(y - rmlui_panel_offset_y + 0.5)
                    rmlui_context:ProcessMouseMove(rx, ry, 0)
                    rmlui_context:ProcessMouseButtonDown(b - 1, 0)
                end)
                if not ok then print("rmlui mousepressed error: " .. tostring(err)) end
                if _orig.mousepressed then
                    return _orig.mousepressed(x, y, b, t, c)
                end
            end
            h.mousereleased = function(x, y, b, t, c)
                local ok, err = pcall(function()
                    local rx = math.floor(x - rmlui_panel_offset_x + 0.5)
                    local ry = math.floor(y - rmlui_panel_offset_y + 0.5)
                    rmlui_context:ProcessMouseMove(rx, ry, 0)
                    rmlui_context:ProcessMouseButtonUp(b - 1, 0)
                end)
                if not ok then print("rmlui mousereleased error: " .. tostring(err)) end
                if _orig.mousereleased then
                    return _orig.mousereleased(x, y, b, t, c)
                end
            end
            h.mousemoved = function(x, y, dx, dy, t)
                local ok, err = pcall(function()
                    local rx = math.floor(x - rmlui_panel_offset_x + 0.5)
                    local ry = math.floor(y - rmlui_panel_offset_y + 0.5)
                    rmlui_context:ProcessMouseMove(rx, ry, 0)
                end)
                if not ok then print("rmlui mousemoved error: " .. tostring(err)) end
                if _orig.mousemoved then
                    return _orig.mousemoved(x, y, dx, dy, t)
                end
            end
            h.wheelmoved = function(x, y, px, py, dir)
                local ok, err = pcall(function()
                    rmlui_context:ProcessMouseWheel(y, 0)
                end)
                if not ok then print("rmlui wheelmoved error: " .. tostring(err)) end
                if _orig.wheelmoved then
                    return _orig.wheelmoved(x, y, px, py, dir)
                end
            end
            h.keypressed = function(b, s, r)
                local rmlui_handled = false
                local ok, err = pcall(function()
                    local kid = love_key_to_rml(b)
                    if kid > 0 then
                        -- ProcessKeyDown returns true when NOT consumed (event propagated)
                        rmlui_handled = not rmlui_context:ProcessKeyDown(kid, 0)
                    end
                end)
                if not ok then print("rmlui keypressed error: " .. tostring(err)) end
                if not rmlui_handled and _orig.keypressed then
                    return _orig.keypressed(b, s, r)
                end
            end
            h.keyreleased = function(b, s)
                local rmlui_handled = false
                local ok, err = pcall(function()
                    local kid = love_key_to_rml(b)
                    if kid > 0 then
                        rmlui_handled = not rmlui_context:ProcessKeyUp(kid, 0)
                    end
                end)
                if not ok then print("rmlui keyreleased error: " .. tostring(err)) end
                if not rmlui_handled and _orig.keyreleased then
                    return _orig.keyreleased(b, s)
                end
            end
            h.textinput = function(t)
                local ok, err = pcall(function()
                    rmlui_context:ProcessTextInput(t)
                end)
                if not ok then print("rmlui textinput error: " .. tostring(err)) end
                if _orig.textinput then
                    return _orig.textinput(t)
                end
end
        end
        
        -- Initial setup: load the default RML document and set up the button click handler
        local doc = rmlui_context:LoadDocument("assets/index.rml")
        print("rmlui document loaded: " .. tostring(doc))
        if doc then
            doc:Show()
            local btn = doc:GetElementById("hello-btn")
            print("rmlui hello-btn found: " .. tostring(btn))
            if btn then
                btn:AddEventListener("click", function()
                    print("rmlui button clicked!")
                    local status = doc:GetElementById("status")
                    if status then
                        status.inner_rml = "\240\159\145\139 hello from RmlUi!"
                    end
                end)
            end
        end
    )rml";
    
    luaL_loadstring(L, handler_hook_code.c_str());
    if (lua_pcall(L, 0, 0, 0) != 0) {
        std::cerr << "Error installing handler hooks: " << lua_tostring(L, -1) << std::endl;
        lua_pop(L, 1);
    }
    
    lua_pop(L, 1); // pop love table
    
    std::cout << "RmlUi input hooks installed (RmlUi Lua API)." << std::endl;
}

int love_run(lua_State *L) {
    std::cout << "LOVE Engine: Initializing SDL..." << std::endl;

    // Initialize global arg table
    std::cout << "Setting up arg table..." << std::endl;
    lua_newtable(L);
    lua_pushstring(L, "love_rmlui");
    lua_rawseti(L, -2, 0);
    lua_pushstring(L, "./assets");
    lua_rawseti(L, -2, 1);
    lua_setglobal(L, "arg");

    std::cout << "Requiring love..." << std::endl;
    lua_getglobal(L, "require");
    lua_pushstring(L, "love");
    lua_call(L, 1, 1);
    lua_pushvalue(L, -1);
    lua_setglobal(L, "love");

    // Force OpenGL renderer only
    std::cout << "Setting OpenGL as the only renderer..." << std::endl;
    lua_getglobal(L, "love");
    lua_getfield(L, -1, "_setRenderers");
    lua_createtable(L, 1, 0);
    lua_pushstring(L, "opengl");
    lua_rawseti(L, -2, 1);
    lua_call(L, 1, 0);
    lua_pop(L, 1);

    // Add love._exe = true and love.restart
    lua_getglobal(L, "love");
    lua_pushboolean(L, 1);
    lua_setfield(L, -2, "_exe");
    love::luax_pushvariant(L, restartvalue);
    lua_setfield(L, -2, "restart");
    restartvalue = love::Variant();
    lua_pop(L, 1);

    // Require love.boot
    std::cout << "Requiring love.boot..." << std::endl;
    lua_getglobal(L, "require");
    lua_pushstring(L, "love.boot");
    lua_call(L, 1, 1);
    if (!lua_isfunction(L, -1)) {
        std::cerr << "Error: love.boot is not a function!" << std::endl;
        return -1;
    }

    // Store boot function in registry
    lua_pushinteger(L, 0xDEADBEEF);
    lua_pushvalue(L, -2);
    lua_settable(L, LUA_REGISTRYINDEX);
    lua_pop(L, 1);

    // Create a new thread for the boot coroutine
    lua_State *thread = lua_newthread(L);

    // Push boot function onto thread
    lua_pushinteger(thread, 0xDEADBEEF);
    lua_gettable(thread, LUA_REGISTRYINDEX);

    int nres;
    bool booted = false;

    std::cout << "Starting LOVE boot process..." << std::endl;

    while (true) {
        int res = love::luax_resume(thread, 0, &nres);

        if (res == LUA_YIELD) {
            if (!booted) {
                booted = true;
                std::cout << "LOVE initialization complete, window created." << std::endl;

                auto *w = love::Module::getInstance<love::window::Window>(love::Module::M_WINDOW);
                if (w) {
                    g_window = (SDL_Window *)w->getHandle();
                    g_love_gl_context = SDL_GL_GetCurrentContext();
                    std::cout << "Got LOVE SDL window: " << g_window
                              << ", GL context: " << g_love_gl_context << std::endl;

                    int width = w->getWidth();
                    int height = w->getHeight();
                    std::cout << "Window dimensions: " << width << "x" << height << std::endl;

                    love::setDeprecationOutputEnabled(false);
                    
                    // Create a separate GL context for RmlUi on the same window.
                    // Each context has its own GL state machine, so RmlUi cannot
                    // corrupt LÖVE's state. Both render to the same FBO 0 (system
                    // backbuffer), compositing via the panel viewport.
                    g_rmlui_gl_context = SDL_GL_CreateContext(g_window);
                    
                    // Initialize RmlUi in its own context.
                    // This registers all RmlUi Lua types and pushes rmlui_context as a global.
                    SDL_GL_MakeCurrent(g_window, g_rmlui_gl_context);
                    RmlUi::Get().Init(width, height, L);
                    rmlui_register_utils(L);
                    
                    int panel_w = width - 20;
                    int panel_h = 120;
                    int panel_x = 10;
                    int panel_y = height - panel_h - 10;
                    RmlUi::Get().SetPanelViewport(panel_w, panel_h, panel_x, panel_y);
                    
                    // Push panel offset globals to Lua for input coordinate conversion
                    lua_pushinteger(L, panel_x);
                    lua_setglobal(L, "rmlui_panel_offset_x");
                    lua_pushinteger(L, panel_y);
                    lua_setglobal(L, "rmlui_panel_offset_y");
                    
                    // Switch back to LÖVE's context
                    SDL_GL_MakeCurrent(g_window, g_love_gl_context);
                    
                    std::cout << "RmlUi initialized in separate GL context." << std::endl;
                    
                    // Install hooks (no draw wrapper or metatable — separate contexts
                    // isolate GL state, so RmlUi can never corrupt LÖVE's state)
                    install_input_wrappers(L);
                    install_present_hook(L);
                    std::cout << "RmlUi panel ready (separate GL context)." << std::endl;
                }
            } else {
                // Main loop iteration complete - no draw wrapper
            }
        } else if (res == 0) {
            std::cout << "LOVE application exited normally." << std::endl;
            break;
        } else {
            const char *err = lua_tostring(thread, -1);
            std::cerr << "LOVE boot coroutine crashed: " << (err ? err : "unknown error") << std::endl;
            break;
        }
    }

    return 0;
}
