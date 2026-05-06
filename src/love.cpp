#include "love.h"
#include <iostream>
#include <SDL3/SDL.h>

// Disable LÖVE's deprecation output to prevent Deprecations::draw from crashing
#include <common/deprecation.h>

// Include LOVE's Shader system so we can re-bind the default shader after RmlUi renders
#include "graphics/Shader.h"
#include "graphics/Graphics.h"

// Include LOVE's GL function pointers
#include "glad.hpp"
#include "gladfuncs.hpp"
using namespace glad;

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

enum DoneAction { DONE_QUIT, DONE_RESTART };

static love::Variant restartvalue;
static int retval = 0;

void love_register(lua_State *L) {
    love_preload(L, luaopen_love, "love");
    std::cout << "LOVE modules preloaded." << std::endl;
}

// Core profile VAO fallback - LOVE's mainVAO gets unbound during boot
static GLuint g_backup_vao = 0;

// Get the current VAO binding from GL directly
static GLuint get_current_vao() {
    GLint vao = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &vao);
    return (GLuint)vao;
}



// Force LOVE to re-bind its default shader, restoring Shader::current
// tracking. Uses attach() which also rebinds textures and buffers.
static void restore_love_default_shader() {
    auto *defaultShader = love::graphics::Shader::standardShaders[love::graphics::Shader::STANDARD_DEFAULT];
    if (defaultShader) {
        love::graphics::Shader::current = nullptr;
        defaultShader->attach();
    }
}

static int g_rmlui_frame_count = 0;

static void rmlui_render_frame() {
    try {
        g_rmlui_frame_count++;
        
        // Save critical LOVE GL state that RmlUi may corrupt.
        // RmlUi's EndFrame restores most state, but leaves texture
        // unit 0 and GL_ARRAY_BUFFER tracking out of sync with LOVE.
        GLint saved_viewport[4];
        glGetIntegerv(GL_VIEWPORT, saved_viewport);
        GLint saved_array_buffer = 0, saved_element_buffer = 0;
        glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &saved_array_buffer);
        glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &saved_element_buffer);
        GLint saved_tex0 = 0;
        glActiveTexture(GL_TEXTURE0);
        glGetIntegerv(GL_TEXTURE_BINDING_2D, &saved_tex0);
        
        RmlUi::Get().Update(0.016f);
        RmlUi::Get().Render();
        
        // Restore LOVE's state that RmlUi may have changed
        restore_love_default_shader();
        glViewport(saved_viewport[0], saved_viewport[1],
                   saved_viewport[2], saved_viewport[3]);
        glBindBuffer(GL_ARRAY_BUFFER, (GLuint)saved_array_buffer);
        glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, (GLuint)saved_element_buffer);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, (GLuint)saved_tex0);
    } catch (const std::exception &e) {
        std::cerr << "Exception in rmlui_render_frame: " << e.what() << std::endl;
    } catch (...) {
        std::cerr << "Exception in rmlui_render_frame" << std::endl;
    }
}

static int g_draw_counter = 0;

// Minimal draw wrapper: just delegates to the underlying draw function.
// We also restore LOVE's shader before drawing in case RmlUi left it dirty.
static int l_draw_and_composite(lua_State *L_) {
    // Restore LOVE's default shader and VAO before the draw runs
    restore_love_default_shader();
    GLint cur_vao;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &cur_vao);
    if (cur_vao == 0 && g_backup_vao != 0) glBindVertexArray(g_backup_vao);
    
    // Call the current underlying LOVE draw function.
    lua_getglobal(L_, "love");
    lua_getfield(L_, -1, "_rmlui_orig_draw");
    if (!lua_isfunction(L_, -1)) {
        lua_pop(L_, 1);
        lua_getfield(L_, -1, "_orig_draw");
    }
    if (lua_isfunction(L_, -1)) {
        lua_call(L_, 0, 0);
    } else {
        lua_pop(L_, 1);
    }
    lua_pop(L_, 1);
    
    return 0;
}

static void install_draw_wrapper(lua_State *L) {
    lua_getglobal(L, "love");

    // Get current love.draw (if any) and store as _orig_draw
    lua_getfield(L, -1, "draw");
    if (lua_isfunction(L, -1)) {
        lua_pushvalue(L, -1);
        lua_setfield(L, -3, "_orig_draw");
    }
    lua_pop(L, 1);

    // Use LOVE's mainVAO (saved before RmlUi unbound it)
    if (g_backup_vao != 0) {
        glBindVertexArray(g_backup_vao);
    } else {
        glGenVertexArrays(1, &g_backup_vao);
        glBindVertexArray(g_backup_vao);
    }
    
    // Install our draw wrapper
    lua_pushcfunction(L, l_draw_and_composite);
    lua_setfield(L, -2, "draw");
    
    // Save the initial draw as _rmlui_orig_draw and our wrapper as _rmlui_composite_draw
    lua_pushstring(L, "_rmlui_orig_draw");
    lua_getfield(L, -2, "_orig_draw");
    lua_settable(L, -3);
    
    lua_pushstring(L, "_rmlui_composite_draw");
    lua_getfield(L, -1, "draw");
    lua_settable(L, -3);
    
    // Install metatable to protect love.draw from overwrites.
    // exf.run()/exf.resume() in the example browser set love.draw directly,
    // which would remove our wrapper. The metatrable stores new draw functions
    // in _rmlui_orig_draw and always returns our wrapper from love.draw.
    const char *proxy_code = R"(
        if not love._rmlui_protected then
            love._rmlui_orig_draw = love._orig_draw
            love._rmlui_composite_draw = love.draw
            
            local mt = getmetatable(love) or {}
            mt.__index = function(t, k)
                if k == "draw" then return t._rmlui_composite_draw end
                return rawget(t, k)
            end
            mt.__newindex = function(t, k, v)
                if k == "draw" then t._rmlui_orig_draw = v
                else rawset(t, k, v) end
            end
            setmetatable(love, mt)
            love._rmlui_protected = true
        end
    )";
    if (luaL_loadstring(L, proxy_code) == 0)
        lua_pcall(L, 0, 0, 0);
    
    lua_pop(L, 1);
    
    std::cout << "RmlUi panel ready." << std::endl;
}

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
            
            // Present hook: flush LOVE's draws, render RmlUi, present.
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
    std::cout << "Present hook installed." << std::endl;
}

// C function that binds the backup VAO (registered as _rmlui_bind_vao)
// Called from Lua handler hooks before dispatching to original handlers.
static int l_rmlui_bind_vao(lua_State *L) {
    GLint cur_vao;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &cur_vao);
    if (cur_vao == 0 && g_backup_vao != 0) {
        glBindVertexArray(g_backup_vao);
    }
    return 0;
}

static void install_input_wrappers(lua_State *L) {
    // Register the VAO-binding C function for Lua hooks
    lua_pushcfunction(L, l_rmlui_bind_vao);
    lua_setglobal(L, "_rmlui_bind_vao");
    
    lua_getglobal(L, "love");
    
    // Hook love.handlers - these dispatch events directly with individual args.
    // LOVE 12 signature sources from callbacks.lua:
    //   mousepressed(x,y,b,t,c), mousemoved(x,y,dx,dy,t), etc.
    // All hooks call _rmlui_bind_vao() before dispatching to the original handler
    // to prevent GL_INVALID_OPERATION from LOVE drawing with VAO=0.
    std::string handler_hook_code = R"(
        -- Save original handlers by copying references
        local _orig = {}
        local h = love.handlers
        if h then
            for k, v in pairs(h) do _orig[k] = v end
            
            -- Hook: forward to RmlUi, bind VAO, then call original
            h.mousepressed = function(x, y, b, t, c)
                local ok, err = pcall(function()
                    if rmlui and rmlui.mousePressed then rmlui.mousePressed(x, y, b) end
                end)
                if not ok then end
                if _orig.mousepressed then
                    _rmlui_bind_vao()
                    return _orig.mousepressed(x, y, b, t, c)
                end
            end
            h.mousereleased = function(x, y, b, t, c)
                local ok, err = pcall(function()
                    if rmlui and rmlui.mouseReleased then rmlui.mouseReleased(x, y, b) end
                end)
                if _orig.mousereleased then
                    _rmlui_bind_vao()
                    return _orig.mousereleased(x, y, b, t, c)
                end
            end
            h.mousemoved = function(x, y, dx, dy, t)
                local ok, err = pcall(function()
                    if rmlui and rmlui.mouseMoved then rmlui.mouseMoved(x, y) end
                end)
                if _orig.mousemoved then
                    _rmlui_bind_vao()
                    return _orig.mousemoved(x, y, dx, dy, t)
                end
            end
            h.wheelmoved = function(x, y, px, py, dir)
                local ok, err = pcall(function()
                    if rmlui and rmlui.wheelMoved then rmlui.wheelMoved(x, y) end
                end)
                if _orig.wheelmoved then
                    _rmlui_bind_vao()
                    return _orig.wheelmoved(x, y, px, py, dir)
                end
            end
            h.keypressed = function(b, s, r)
                local consumed = false
                local ok, err = pcall(function()
                    if rmlui and rmlui.keyPressed then consumed = rmlui.keyPressed(b, s) end
                end)
                if not consumed and _orig.keypressed then
                    _rmlui_bind_vao()
                    return _orig.keypressed(b, s, r)
                end
            end
            h.keyreleased = function(b, s)
                local ok, err = pcall(function()
                    if rmlui and rmlui.keyReleased then rmlui.keyReleased(b, s) end
                end)
                if _orig.keyreleased then
                    _rmlui_bind_vao()
                    return _orig.keyreleased(b, s)
                end
            end
            h.textinput = function(t)
                local ok, err = pcall(function()
                    if rmlui and rmlui.textInput then rmlui.textInput(t) end
                end)
                if _orig.textinput then
                    _rmlui_bind_vao()
                    return _orig.textinput(t)
                end
            end
        end
    )";
    
    luaL_loadstring(L, handler_hook_code.c_str());
    if (lua_pcall(L, 0, 0, 0) != 0) {
        std::cerr << "Error installing handler hooks: " << lua_tostring(L, -1) << std::endl;
        lua_pop(L, 1);
    }
    
    lua_pop(L, 1); // pop love table
    
    std::cout << "RmlUi input hooks installed." << std::endl;
}

int love_run(lua_State *L) {
    std::cout << "LOVE Engine: Initializing SDL..." << std::endl;

    std::cout << "Preloading love..." << std::endl;
    love_preload(L, luaopen_love, "love");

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
                    SDL_Window *sdlWindow = (SDL_Window *)w->getHandle();
                    SDL_GLContext glContext = SDL_GL_GetCurrentContext();
                    std::cout << "Got LOVE SDL window: " << sdlWindow
                              << ", GL context: " << glContext << std::endl;

                    int width = w->getWidth();
                    int height = w->getHeight();
                    std::cout << "Window dimensions: " << width << "x" << height << std::endl;

                    love::setDeprecationOutputEnabled(false);
                    
                    // Force non-persistent buffer mapping to prevent macOS Metal
                    // translation layer from invalidating mapped buffers when
                    // RmlUi creates GL resources.
                    glad::GLAD_ARB_buffer_storage = GL_FALSE;
                    
                    // Save VAO before RmlUi init (which unbinds it)
                    g_backup_vao = get_current_vao();
                    
                    RmlUi::Get().Init(width, height, "./assets");
                    
                    // Set RmlUi viewport to a panel at the bottom
                    int panel_w = width - 20;
                    int panel_h = 120;
                    int panel_x = 10;
                    int panel_y = height - panel_h - 10;
                    RmlUi::Get().SetPanelViewport(panel_w, panel_h, panel_x, panel_y);
                    RmlUi::Get().LoadDocument("assets/index.rml");
                    std::cout << "RmlUi initialized." << std::endl;
                    
                    // Restore LOVE's default shader which RmlUi::Init may have unbinded
                    restore_love_default_shader();
                    
                    // Install wrappers
                    install_draw_wrapper(L);
                    install_input_wrappers(L);
                    install_present_hook(L);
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
