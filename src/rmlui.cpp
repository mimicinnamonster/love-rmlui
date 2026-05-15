#include "rmlui.h"
#include "hotreload.h"
#include "sdl.h"

// Default asset root — overridden by CLI arg in main.cpp
std::string g_asset_root = "./";

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Factory.h>
#include <RmlUi/Core/Input.h>
#include <RmlUi/Core/MeshUtilities.h>
#include <RmlUi/Lua/Lua.h>
#include <RmlUi/Lua/LuaType.h>
#include <chrono>
#include <iostream>
#include <lua.h>
#include <string>
#include <unordered_map>

#include <common/runtime.h>
#include <modules/graphics/Graphics.h>
#include <modules/love/love.h>
#include <modules/window/Window.h>

// OpenGL (core profile, no deprecated functions)
#define GL_SILENCE_DEPRECATION
#include <OpenGL/gl3.h>

// Per-element shader uniforms
// Frame uniforms: set from Lua via element:set_shader_uniform(),
// keyed by Element pointer, forwarded to the shader every frame.
static std::unordered_map<Rml::Element*, Rml::Dictionary> g_frame_uniforms;

// Bridge: decorator → renderer.
// Set by ParamShaderDecorator::RenderElement before geometry.Render(),
// read by CustomRenderInterface::RenderShader to forward per-instance
// and per-frame uniforms to the active GLSL program.
static Rml::Dictionary g_current_instance_uniforms;

// Tracks the first render time per element (set once per hover, persists
// across GenerateElementData calls so _startTime isn't continuously reset).
// Cleaned up in ReleaseElementData when the decorator is destroyed.
static std::unordered_map<Rml::Element*, float> g_hover_start_times;

// Simple passthrough vertex shader for drawing the background texture into
// RmlUi's layer 0.  We cannot use RmlUi's internal shaders because they are
// private to the GL3 backend.
static const char* bg_vert_src = R"(
#version 330
in vec2 inPosition;
in vec2 inTexCoord0;
out vec2 fragTexCoord;
void main() {
    fragTexCoord = inTexCoord0;
    gl_Position = vec4(inPosition, 0.0, 1.0);
}
)";

static const char* bg_frag_src = R"(
#version 330
uniform sampler2D _tex;
in vec2 fragTexCoord;
out vec4 finalColor;
void main() {
    finalColor = texture(_tex, fragTexCoord);
}
)";

// LOVE integration — present hook
static int l_rmlui_with_love(lua_State *L) {
  lua_getglobal(L, "love");
  lua_getfield(L, -1, "graphics");

  if (lua_istable(L, -1)) {
    lua_getfield(L, -1, "present");
    if (lua_isfunction(L, -1)) {
      // Only install the hook once — on hot-restart the present
      // wrapper is already in place from the first cycle.
      lua_getfield(L, -2, "_orig_present");
      bool already_hooked = lua_isfunction(L, -1);
      lua_pop(L, 1);

      if (!already_hooked) {
        // Save original present
        lua_pushvalue(L, -1);
        lua_setfield(L, -3, "_orig_present");
        lua_pop(L, 1);
      }

      // Install wrapper
      lua_pushcfunction(L, [](lua_State *L_) -> int {
        auto *gfx = love::Module::getInstance<love::graphics::Graphics>(
            love::Module::M_GRAPHICS);
        if (gfx)
          gfx->flushBatchedDraws();

        lua_getglobal(L_, "_love_frame_dt");
        float dt = (float)lua_tonumber(L_, -1);
        lua_pop(L_, 1);
        if (dt <= 0.0f) dt = 0.016f;

        rmlui_render_frame(dt);

        // Fully re-sync LOVE's internal GL state tracking after RmlUi
        // rendered on the same context.  The explicit restore in
        // rmlui_render_frame handles the basics, but only LOVE's own
        // push/reset/rectangle/pop can fix all internal state.
        if (gfx) {
          gfx->push(love::graphics::Graphics::STACK_ALL);
          gfx->reset();
          gfx->setColor(love::Colorf(0, 0, 0, 0));
          gfx->rectangle(love::graphics::Graphics::DRAW_FILL, 0, 0, 1, 1);
          gfx->pop();
        }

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
  return 1;
}

static int luaopen_rmlui(lua_State *L) {
  //  Register love_key_to_rml (key mapping utility)
  lua_pushcfunction(L, [](lua_State *L_) -> int {
    const char *key = luaL_checkstring(L_, 1);
    extern Rml::Input::KeyIdentifier love_key_to_rml(const std::string &key);
    Rml::Input::KeyIdentifier k = love_key_to_rml(key);
    lua_pushinteger(L_, (int)k);
    return 1;
  });
  lua_setglobal(L, "love_key_to_rml");

  // Register _rmlui_element_id_at (queries which RmlUi element is at a point)
  lua_pushcfunction(L, [](lua_State *L_) -> int {
    int x = luaL_checkinteger(L_, 1);
    int y = luaL_checkinteger(L_, 2);
    auto *context = RmlUi::Get().GetContext();
    if (!context) { lua_pushnil(L_); return 1; }
    Rml::Element *el = context->GetElementAtPoint(Rml::Vector2f((float)x, (float)y));
    if (!el || el == context->GetRootElement()) { lua_pushnil(L_); return 1; }
    const Rml::String &id = el->GetId();
    if (id.empty()) { lua_pushnil(L_); }
    else { lua_pushstring(L_, id.c_str()); }
    return 1;
  });
  lua_setglobal(L, "_rmlui_element_id_at");

  // Register _rmlui_resize (called when the window is resized).
  // Always queries the actual SDL window size — during hot restart
  // the Lua parameters (from LOVE's boot setMode default) may be stale.
  lua_pushcfunction(L, (+[](lua_State *L_) -> int {
    int arg_w = luaL_checkinteger(L_, 1);
    int arg_h = luaL_checkinteger(L_, 2);
    int w = 0;
    int h = 0;
    int pw = 0;
    int ph = 0;
    SDL_GetWindowSize(g_window, &w, &h);
    SDL_GetWindowSizeInPixels(g_window, &pw, &ph);
    fprintf(stderr, "[DBG] _rmlui_resize args=%dx%d sdl=%dx%d pixels=%dx%d\n",
            arg_w, arg_h, w, h, pw, ph);
    if (w > 0 && h > 0)
      RmlUi::Get().OnWindowResized(w, h);
    return 0;
  }));
  lua_setglobal(L, "_rmlui_resize");

  // Register _rmlui_create_love_window (called by setMode wrapper)
  lua_pushcfunction(L, [](lua_State *L_) -> int {
    int w = luaL_checkinteger(L_, 1);
    int h = luaL_checkinteger(L_, 2);
    if (!sdl_get_window("love-rmlui", w, h, SDL_WINDOW_RESIZABLE)) {
      lua_pushboolean(L_, false);
      return 1;
    }
    lua_pushboolean(L_, true);
    return 1;
  });
  lua_setglobal(L, "_rmlui_create_love_window");

  // Lazily initialise RmlUi (SDL window, renderer, context, panel viewport).
  {
    int width = 800, height = 600;
    SDL_GetWindowSize(g_window, &width, &height);
    if (!sdl_get_window("rmlui", width, height, SDL_WINDOW_RESIZABLE)) {
      std::cerr << "_rmlui_ensure_subsystem: sdl_get_window failed."
                << std::endl;
    } else {
      SDL_GetWindowSize(g_window, &width, &height);

      sdl_make_rmlui_context_current();
      RmlUi::Get().Init(width, height, L);

      // Register WithLove on the Context methods table so rmlui:WithLove()
      // works. This runs after RmlUi::Init() has set up the "Context" global
      // via RegisterTypes().
      lua_getglobal(L, "Context");
      if (lua_istable(L, -1)) {
        lua_pushcfunction(L, l_rmlui_with_love);
        lua_setfield(L, -2, "WithLove");
        lua_pop(L, 1);
      } else {
        lua_pop(L, 1);
      }

      sdl_restore_previous_context();

      std::cout << "RmlUi subsystem initialised (" << width << "x" << height
                << ")." << std::endl;
    }
  }

  // Install require hook for love.window.setMode and love.graphics.present
  luaL_loadstring(L, R"lua(
        do
            local _orig_require = require
            require = function(name)
                local mod = _orig_require(name)
                if name == "love.window" and love and love.window and love.window.setMode then
                    -- Replace setMode: create our SDL window, then adopt it into
                    -- LOVE (handled by love.cpp's functions).
                    love.window.setMode = function(w, h, flags)
                        local ok, err = pcall(_rmlui_create_love_window, w, h)
                        if not ok then
                            print("RmlUi window error: " .. tostring(err))
                            return false
                        end
                        local ok2, err2 = pcall(_love_adopt_window)
                        if not ok2 then
                            print("LOVE adopt error: " .. tostring(err2))
                            return false
                        end
                        local ok3, err3 = pcall(_love_init_graphics, w, h)
                        if not ok3 then
                            print("LOVE graphics init error: " .. tostring(err3))
                            return false
                        end
                        pcall(_rmlui_resize, w, h)
                        return true, w, h
                    end
                    require = _orig_require -- bring back og
                end
                return mod
            end
        end
    )lua");
  if (lua_pcall(L, 0, 0, 0) != 0) {
    std::cerr << "Error installing require hook: " << lua_tostring(L, -1)
              << std::endl;
    lua_pop(L, 1);
  }

  // Return the rmlui module table.
  lua_newtable(L);
  lua_pushboolean(L, 1);
  lua_setfield(L, -2, "loaded");

  std::cout << "RmlUi module loaded (hooks installed)." << std::endl;
  return 1;
}

// Preloader registration (called from main.cpp)
void rmlui_init(lua_State *L) {
  lua_getglobal(L, "package");
  lua_getfield(L, -1, "preload");
  lua_pushcfunction(L, luaopen_rmlui);
  lua_setfield(L, -2, "rmlui");
  lua_pop(L, 2);
  std::cout << "RmlUi preloader registered (package.preload[\"rmlui\"])."
            << std::endl;
}

// RmlUi class implementation

// GLAD / RmlGL3 should be initialized *once* per process.  Re-initializing
// after Rml::Shutdown() causes gladLoaderLoadGL() to return 0 on macOS.
// We cache this so hot-restart cycles skip RmlGL3::Initialize().
static bool rmlgl3_initialized_ = false;

void RmlUi::Init(int width, int height, lua_State *L) {
  shutdown_done_ = false;

  if (!rmlgl3_initialized_) {
    Rml::String init_message;
    if (!RmlGL3::Initialize(&init_message)) {
      std::cerr << "Failed to initialize GL: " << init_message << std::endl;
      return;
    }
    rmlgl3_initialized_ = true;
  }

  // On hot restart, Rml::Shutdown() nulled the render and system interface
  // pointers. Re-register them before calling Rml::Initialise() so it does
  // not create defaults and so that the Lua plugin can use them.
  if (!renderer) {
    renderer = new CustomRenderInterface();
  }
  Rml::SetRenderInterface(renderer);
  Rml::SetSystemInterface(this);
  Rml::SetFileInterface(&assets_file_interface_);

  // Rml::Initialise() is safe to call on each hot-restart cycle because
  // PrepareForRestart() calls Rml::Shutdown(), which resets the internal
  // 'initialised' flag back to false.  Rml::Initialise() only asserts if
  // already initialised and Shutdown was not called.
  Rml::Initialise();

  // Replace the built-in "shader" decorator with ours that supports
  // extra CSS properties (intensity, etc.) forwarded as GLSL uniforms.
  // CSS usage:  decorator: shader("path.glsl" <intensity>);
  // Factory::Shutdown() clears all instancers in the map, so we must
  // re-register on every cycle.  We cannot use a function-local static
  // because RegisterProperty() called in the constructor stores raw
  // pointers to PropertyParser objects from StyleSheetSpecification,
  // which are destroyed by Rml::Shutdown() and re-created on the next
  // Rml::Initialise() — the old pointers would dangle.
  // Instead, allocate a fresh instancer each cycle.
  delete param_shader_instancer_;
  param_shader_instancer_ = new ParamShaderDecoratorInstancer();
  Rml::Factory::RegisterDecoratorInstancer("shader",
                                           param_shader_instancer_);

  {
    int pw = width, ph = height;
    SDL_GetWindowSizeInPixels(g_window, &pw, &ph);
    fprintf(stderr, "[DBG] Init(%d, %d) pixels=%dx%d\n", width, height, pw, ph);
  }

  // Create context and viewport matching the initial window size.
  if (!context)
    context = Rml::CreateContext("main", Rml::Vector2i(width, height));
  else
    context->SetDimensions(Rml::Vector2i(width, height));

  // Load a font for RmlUi.
  if (!Rml::LoadFontFace("/System/Library/Fonts/Supplemental/Arial.ttf")) {
    std::cout << "Warning: Could not load Arial font" << std::endl;
  }

  if (renderer) {
    renderer->SetViewport(width, height);
  }

  // Compile the simple background passthrough shader
  initBackgroundShader();

  // Initialize RmlUi's Lua bindings on the existing Lua state.
  Rml::Lua::Initialise(L);

  // Register Element:set_shader_uniform(key, value) for per-frame custom uniforms.
  // Usage:  btn:set_shader_uniform("_glow", 0.5)
  // Supports: number → float, boolean → int, {x,y} → vec2, {x,y,z} → vec3, {x,y,z,w} → vec4
  lua_getglobal(L, "Element");
  if (lua_istable(L, -1)) {
    lua_pushcfunction(L, [](lua_State *L_) -> int {
      auto *element = Rml::Lua::LuaType<Rml::Element>::check(L_, 1);
      if (!element) return 0;
      const char *key = luaL_checkstring(L_, 2);

      Rml::Variant val;
      switch (lua_type(L_, 3)) {
        case LUA_TNUMBER:
          val = static_cast<float>(lua_tonumber(L_, 3));
          break;
        case LUA_TBOOLEAN:
          val = static_cast<int>(lua_toboolean(L_, 3));
          break;
        case LUA_TTABLE: {
          lua_len(L_, 3);
          lua_Integer len = lua_tointeger(L_, -1);
          lua_pop(L_, 1);
          if (len == 2) {
            float v[2];
            for (int i = 0; i < 2; i++) { lua_rawgeti(L_, 3, i + 1); v[i] = static_cast<float>(lua_tonumber(L_, -1)); lua_pop(L_, 1); }
            val = Rml::Vector2f(v[0], v[1]);
          } else if (len == 3) {
            float v[3];
            for (int i = 0; i < 3; i++) { lua_rawgeti(L_, 3, i + 1); v[i] = static_cast<float>(lua_tonumber(L_, -1)); lua_pop(L_, 1); }
            val = Rml::Vector3f(v[0], v[1], v[2]);
          } else if (len >= 4) {
            float v[4];
            for (int i = 0; i < 4; i++) { lua_rawgeti(L_, 3, i + 1); v[i] = static_cast<float>(lua_tonumber(L_, -1)); lua_pop(L_, 1); }
            val = Rml::Vector4f(v[0], v[1], v[2], v[3]);
          }
          break;
        }
        default:
          break;
      }

      if (val.GetType() != Rml::Variant::NONE)
        g_frame_uniforms[element][key] = std::move(val);

      return 0;
    });
    lua_setfield(L, -2, "set_shader_uniform");
    lua_pop(L, 1);
  }

  // Push the RmlUi context as the "rmlui" global.
  Rml::Lua::LuaType<Rml::Context>::push(L, context, false);
  lua_setglobal(L, "rmlui");

  // Install proxy to auto-watch documents loaded via rmlui:LoadDocument.
  // This runs before user code, so the proxy is active when the user
  // calls rmlui:LoadDocument() at the top level of their main.lua.
  // Push the asset root for file-watching path resolution.
  lua_pushstring(L, g_asset_root.c_str());
  lua_setglobal(L, "_asset_root");
#ifndef NDEBUG
  luaL_loadstring(L, R"lua(
    do
      local _asset_root = _asset_root
      local _ctx = rmlui
      local _rmlui_docs = {}
      local _proxy = setmetatable({}, {
        __index = function(t, k)
          if k == "LoadDocument" then
            return function(_, path)
              if _love_add_watch then
                _love_add_watch(_asset_root .. path)
              end
              local doc = _ctx:LoadDocument(path)
              if doc then
                _rmlui_docs[path] = doc
              end
              return doc
            end
          end
          -- Wrap functions so self is always _ctx (the Context userdata),
          -- not the proxy table.  RmlUi's Lua thunk uses check(L,1) to
          -- extract the C++ pointer from the first argument — if that
          -- argument is a table (the proxy) instead of a userdata the
          -- thunk silently returns nil and the method does nothing.
          -- On hot-restart, RmlUi's Lua bindings may return non-function
          -- values (nil, stale number) for method lookups.  Guard against
          -- "attempt to call a number/nil value" by returning a no-op.
          -- Pass through other value types (string, table, etc.) so property
          -- reads like rmlui.name still work.
          local val = _ctx[k]
          if type(val) == "function" then
            return function(_, ...)
              return val(_ctx, ...)
            end
          end
          if val == nil or type(val) == "number" then
            return function() end
          end
          return val
        end,
        __newindex = function(t, k, v)
          _ctx[k] = v
        end
      })
      rmlui = _proxy
    end
  )lua");
  if (lua_pcall(L, 0, 0, 0) != 0) {
    std::cerr << "rmlui proxy error: " << lua_tostring(L, -1) << std::endl;
    lua_pop(L, 1);
  }
#endif


}

void RmlUi::PrepareForRestart() {
  shutdown_done_ = false;

  // Full RmlUi shutdown clears all contexts (detaching all event listeners,
  // which destroys LuaEventListeners on the still-alive Lua state), notifies
  // all plugins including the Lua plugin (LuaPlugin::OnShutdown() sets the
  // internal g_L = nullptr), and resets the 'initialised' flag so that the
  // next Rml::Initialise() call on Init() works fresh.
  Rml::Shutdown();

  // The context was destroyed by Rml::Shutdown().
  context = nullptr;

  // DON'T delete or null the renderer!  It holds GL resources (shader
  // programs, VAOs, VBOs) that are tied to our persistent GL context.
  // Rml::Shutdown() only clears the RenderManager (compiled geometry
  // cache), not the renderer object itself.  We re-register it in Init().

  // Delete the custom shader decorator instancer.  Factory::Shutdown()
  // already cleared the decorator_instancers map (by calling
  // Factory::Shutdown() inside Rml::Shutdown()), so the Factory no
  // longer references this pointer.
  delete param_shader_instancer_;
  param_shader_instancer_ = nullptr;

  // Clear per-element state accumulated during the previous cycle.
  g_frame_uniforms.clear();
  g_hover_start_times.clear();
  g_current_instance_uniforms.clear();
}

void RmlUi::Shutdown() {
  if (shutdown_done_)
    return;
  shutdown_done_ = true;

  // Make the RmlUi GL context current so that renderer GL destructors
  // (glDeleteProgram, ReleaseGeometry) work on the right context, even
  // though the contexts are shared.
  sdl_make_rmlui_context_current();

  // If this is the final exit (after hot restart cycles), the context
  // was re-created by Init().  Remove it before calling Rml::Shutdown().
  // If PrepareForRestart()+Init() was never called this is the first and
  // only context - also handled.
  if (context) {
    Rml::RemoveContext(context->GetName());
    context = nullptr;
  }
  // Rml::Shutdown() notifies all plugins (including LuaPlugin, which sets
  // g_L = nullptr), resets the 'initialised' flag, and frees CoreData.
  // This may be the second call during the process lifetime (the first
  // was in PrepareForRestart()) but there was a matching Rml::Initialise()
  // call in Init() in between, so it is safe.
  Rml::Shutdown();
  if (renderer) {
    delete renderer;
    renderer = nullptr;
  }
  if (bg_program) {
    glDeleteProgram(bg_program);
    bg_program = 0;
  }
  if (bg_vao) {
    glDeleteVertexArrays(1, &bg_vao);
    bg_vao = 0;
  }
  if (bg_vbo) {
    glDeleteBuffers(1, &bg_vbo);
    bg_vbo = 0;
  }

  g_frame_uniforms.clear();
  g_hover_start_times.clear();
  g_current_instance_uniforms.clear();

  // Restore the previous context (usually LOVE) after cleanup.
  sdl_restore_previous_context();
}

RmlUi::~RmlUi() {
  Shutdown();
}

void RmlUi::SetBackgroundTexture(unsigned int tex_id, int screen_w, int screen_h) {
  background_tex = tex_id;
  capture_width = screen_w;
  capture_height = screen_h;
}

void RmlUi::OnWindowResized(int w, int h) {
  if (context) {
    context->SetDimensions(Rml::Vector2i(w, h));
    context->Update();
  }
  if (renderer)
    renderer->SetViewport(w, h, 0, 0);
}

void RmlUi::UpdateMousePosition() {
  if (!context) return;
  float fx, fy;
  Uint32 buttons = SDL_GetMouseState(&fx, &fy);
  (void)buttons;
  int rx = (int)(fx + 0.5f);
  int ry = (int)(fy + 0.5f);
  context->ProcessMouseMove(rx, ry, 0);
}

void RmlUi::Update(float dt) {
  if (context) {
    context->Update();
  }
}

void RmlUi::Render() {
  if (context && renderer) {
    renderer->BeginFrame();
    renderBackground();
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

void RmlUi::SetMouseCursor(const Rml::String &cursor_name) {
  (void)cursor_name;
}

// Background shader: simple passthrough to draw captured LOVE framebuffer
// into RmlUi's layer 0 so backdrop-filter can access it.
bool RmlUi::initBackgroundShader() {
  // Vertex shader
  GLuint vert = glCreateShader(GL_VERTEX_SHADER);
  glShaderSource(vert, 1, &bg_vert_src, nullptr);
  glCompileShader(vert);
  GLint status = 0;
  glGetShaderiv(vert, GL_COMPILE_STATUS, &status);
  if (!status) {
    std::cerr << "RmlUi bg shader: vertex compile failed" << std::endl;
    glDeleteShader(vert);
    return false;
  }

  // Fragment shader
  GLuint frag = glCreateShader(GL_FRAGMENT_SHADER);
  glShaderSource(frag, 1, &bg_frag_src, nullptr);
  glCompileShader(frag);
  glGetShaderiv(frag, GL_COMPILE_STATUS, &status);
  if (!status) {
    std::cerr << "RmlUi bg shader: fragment compile failed" << std::endl;
    glDeleteShader(vert);
    glDeleteShader(frag);
    return false;
  }

  // Program
  bg_program = glCreateProgram();
  glBindAttribLocation(bg_program, 0, "inPosition");
  glBindAttribLocation(bg_program, 1, "inColor0");
  glBindAttribLocation(bg_program, 2, "inTexCoord0");
  glAttachShader(bg_program, vert);
  glAttachShader(bg_program, frag);
  glLinkProgram(bg_program);

  glDeleteShader(vert);
  glDeleteShader(frag);

  glGetProgramiv(bg_program, GL_LINK_STATUS, &status);
  if (!status) {
    std::cerr << "RmlUi bg shader: link failed" << std::endl;
    glDeleteProgram(bg_program);
    bg_program = 0;
    return false;
  }

  bg_tex_loc = glGetUniformLocation(bg_program, "_tex");

  // Fullscreen quad VAO/VBO
  // Vertices: position (vec2) + texcoord (vec2) interleaved
  const float quad[] = {
    // pos        tex
    -1.f, -1.f,  0.f, 0.f,
     1.f, -1.f,  1.f, 0.f,
     1.f,  1.f,  1.f, 1.f,
    -1.f,  1.f,  0.f, 1.f,
  };

  glGenVertexArrays(1, &bg_vao);
  glGenBuffers(1, &bg_vbo);
  glBindVertexArray(bg_vao);

  glBindBuffer(GL_ARRAY_BUFFER, bg_vbo);
  glBufferData(GL_ARRAY_BUFFER, sizeof(quad), quad, GL_STATIC_DRAW);

  glEnableVertexAttribArray(0); // inPosition
  glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)0);
  glEnableVertexAttribArray(2); // inTexCoord0
  glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, 4 * sizeof(float), (void*)(2 * sizeof(float)));

  glBindVertexArray(0);

  return true;
}

void RmlUi::renderBackground() {
  if (!background_tex || !bg_program)
    return;

  glUseProgram(bg_program);
  glUniform1i(bg_tex_loc, 0);
  glBindTexture(GL_TEXTURE_2D, background_tex);

  glBindVertexArray(bg_vao);
  glDrawArrays(GL_TRIANGLE_FAN, 0, 4);
  glBindVertexArray(0);

  // Let RmlUi know the program state changed
  renderer->ResetProgram();
}

// CustomRenderInterface — runtime GLSL loading via shader(file.glsl)

const char *CustomRenderInterface::kVertSrc = R"(
#version 330
uniform vec2 _translate;
uniform mat4 _transform;
in vec2 inPosition;
in vec4 inColor0;
in vec2 inTexCoord0;
out vec2 fragTexCoord;
out vec4 fragColor;
void main() {
    fragTexCoord = inTexCoord0;
    fragColor = inColor0;
    vec2 translatedPos = inPosition + _translate;
    vec4 outPos = _transform * vec4(translatedPos, 0.0, 1.0);
    gl_Position = outPos;
}
)";

static GLuint compile_gl_shader(GLenum type, const char *source) {
  GLuint shader = glCreateShader(type);
  glShaderSource(shader, 1, &source, nullptr);
  glCompileShader(shader);
  GLint ok = 0;
  glGetShaderiv(shader, GL_COMPILE_STATUS, &ok);
  if (!ok) {
    GLint len = 0;
    glGetShaderiv(shader, GL_INFO_LOG_LENGTH, &len);
    std::string msg(len, '\0');
    glGetShaderInfoLog(shader, len, nullptr, &msg[0]);
    Rml::Log::Message(Rml::Log::LT_ERROR,
      "CustomShader %s compile error:\n%s",
      (type == GL_VERTEX_SHADER ? "vert" : "frag"), msg.c_str());
    glDeleteShader(shader);
    return 0;
  }
  return shader;
}

Rml::CompiledShaderHandle CustomRenderInterface::CompileShader(
    const Rml::String &name, const Rml::Dictionary &params) {
  if (name != "shader")
    return RenderInterface_GL3::CompileShader(name, params);

  std::string value = Rml::Get(params, "value", std::string());
  Rml::Vector2f dims = Rml::Get(params, "dimensions", Rml::Vector2f{});

  if (value.empty() || value == "creation")
    return RenderInterface_GL3::CompileShader(name, params);

  // Cache hit — return existing handle (permanent cache)
  {
    auto it = path_index_.find(value);
    if (it != path_index_.end())
      return it->second;
  }

  // Load via RmlUi's file interface (handles doc-relative paths etc.)
  Rml::FileInterface *fi = Rml::GetFileInterface();
  Rml::FileHandle fh = fi->Open(value);
  if (!fh) {
    Rml::Log::Message(Rml::Log::LT_ERROR,
      "CustomShader: cannot open '%s'", value.c_str());
    return {};
  }
  fi->Seek(fh, 0, SEEK_END);
  size_t sz = fi->Tell(fh);
  fi->Seek(fh, 0, SEEK_SET);
  if (sz == 0) {
    Rml::Log::Message(Rml::Log::LT_ERROR,
      "CustomShader: '%s' is empty", value.c_str());
    fi->Close(fh);
    return {};
  }
  std::string src(sz, '\0');
  fi->Read(&src[0], sz, fh);
  fi->Close(fh);

  // Prepend #version if the user forgot
  size_t fc = src.find_first_not_of(" \t\n\r\v\f");
  if (fc == std::string::npos || src.compare(fc, 8, "#version") != 0)
    src = "#version 330\n" + src;

  // Compile
  GLuint vert = compile_gl_shader(GL_VERTEX_SHADER, kVertSrc);
  if (!vert) return {};
  GLuint frag = compile_gl_shader(GL_FRAGMENT_SHADER, src.c_str());
  if (!frag) { glDeleteShader(vert); return {}; }

  GLuint prog = glCreateProgram();
  glBindAttribLocation(prog, 0, "inPosition");
  glBindAttribLocation(prog, 1, "inColor0");
  glBindAttribLocation(prog, 2, "inTexCoord0");
  glAttachShader(prog, vert);
  glAttachShader(prog, frag);
  glLinkProgram(prog);
  glDeleteShader(vert);
  glDeleteShader(frag);

  GLint ok = 0;
  glGetProgramiv(prog, GL_LINK_STATUS, &ok);
  if (!ok) {
    GLint len = 0;
    glGetProgramiv(prog, GL_INFO_LOG_LENGTH, &len);
    std::string msg(len, '\0');
    glGetProgramInfoLog(prog, len, nullptr, &msg[0]);
    Rml::Log::Message(Rml::Log::LT_ERROR,
      "CustomShader link error:\n%s", msg.c_str());
    glDeleteProgram(prog);
    return {};
  }

  Rml::CompiledShaderHandle h = next_handle_++;
  ShaderEntry e;
  e.program    = static_cast<unsigned>(prog);
  e.dimensions = dims;
  e.parameters = params;
  shaders_[h]    = e;
  path_index_[value] = h;

  Rml::Log::Message(Rml::Log::LT_INFO,
    "CustomShader: loaded '%s' (handle %zu)", value.c_str(), (size_t)h);
  return h;
}

void CustomRenderInterface::RenderShader(
    Rml::CompiledShaderHandle shader,
    Rml::CompiledGeometryHandle geometry,
    Rml::Vector2f translation, Rml::TextureHandle texture) {
  auto it = shaders_.find(shader);
  if (it == shaders_.end()) {
    RenderInterface_GL3::RenderShader(shader, geometry, translation, texture);
    return;
  }

  const ShaderEntry &entry = it->second;
  GLuint prog = entry.program;

  glUseProgram(prog);

  // Standard uniforms that match RmlUi's built-in conventions
  const Rml::Matrix4f &xf = GetTransform();
  glUniformMatrix4fv(glGetUniformLocation(prog, "_transform"),
                     1, GL_FALSE, xf.data());
  glUniform2fv(glGetUniformLocation(prog, "_translate"), 1, &translation.x);

  // Custom uniforms useful for animated / procedural effects
  float t = static_cast<float>(Rml::GetSystemInterface()->GetElapsedTime());
  glUniform1f(glGetUniformLocation(prog, "_time"), t);
  glUniform2f(glGetUniformLocation(prog, "_dimensions"),
              entry.dimensions.x, entry.dimensions.y);

  // Forward decorator parameters as GLSL uniforms
  for (const auto &[key, val] : entry.parameters) {
    if (key == "value" || key == "dimensions") continue;
    GLint loc = glGetUniformLocation(prog, key.c_str());
    if (loc < 0) continue;

    switch (val.GetType()) {
      case Rml::Variant::FLOAT:
        glUniform1f(loc, val.Get<float>());
        break;
      case Rml::Variant::INT:
      case Rml::Variant::INT64:
        glUniform1i(loc, static_cast<int>(val.Get<int64_t>()));
        break;
      case Rml::Variant::VECTOR2:
        {
          auto v = val.Get<Rml::Vector2f>();
          glUniform2f(loc, v.x, v.y);
        }
        break;
      case Rml::Variant::VECTOR3:
        {
          auto v = val.Get<Rml::Vector3f>();
          glUniform3f(loc, v.x, v.y, v.z);
        }
        break;
      case Rml::Variant::COLOURF:
      case Rml::Variant::VECTOR4:
        {
          auto v = val.Get<Rml::Vector4f>();
          glUniform4f(loc, v.x, v.y, v.z, v.w);
        }
        break;
      default:
        break;
    }
  }

  // Forward per-instance and per-frame uniforms (set via the static bridge
  // in ParamShaderDecorator::RenderElement).
  for (const auto &[key, val] : g_current_instance_uniforms) {
    GLint loc = glGetUniformLocation(prog, key.c_str());
    if (loc < 0) continue;

    switch (val.GetType()) {
      case Rml::Variant::FLOAT:
        glUniform1f(loc, val.Get<float>());
        break;
      case Rml::Variant::INT:
      case Rml::Variant::INT64:
        glUniform1i(loc, static_cast<int>(val.Get<int64_t>()));
        break;
      case Rml::Variant::VECTOR2:
        {
          auto v = val.Get<Rml::Vector2f>();
          glUniform2f(loc, v.x, v.y);
        }
        break;
      case Rml::Variant::VECTOR3:
        {
          auto v = val.Get<Rml::Vector3f>();
          glUniform3f(loc, v.x, v.y, v.z);
        }
        break;
      case Rml::Variant::COLOURF:
      case Rml::Variant::VECTOR4:
        {
          auto v = val.Get<Rml::Vector4f>();
          glUniform4f(loc, v.x, v.y, v.z, v.w);
        }
        break;
      default:
        break;
    }
  }

  // Texture (usually 0 for shader decorators, but support it anyway)
  if (texture) {
    glUniform1i(glGetUniformLocation(prog, "_tex"), 0);
    glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(texture));
  }

  // Draw the geometry (the handle is Gfx::CompiledGeometryData* under the hood)
  const GeomData *gd = reinterpret_cast<const GeomData *>(geometry);
  glBindVertexArray(gd->vao);
  glDrawElements(GL_TRIANGLES, gd->draw_count, GL_UNSIGNED_INT, nullptr);
  glBindVertexArray(0);
  glBindTexture(GL_TEXTURE_2D, 0);

  ResetProgram();
}

void CustomRenderInterface::ReleaseShader(Rml::CompiledShaderHandle /*shader*/) {
  // Permanent cache — shaders live for the app lifetime
  // and are cleaned up in the destructor.
}

CustomRenderInterface::~CustomRenderInterface() {
  for (auto &[h, e] : shaders_) {
    if (e.program) glDeleteProgram(static_cast<GLuint>(e.program));
  }
  shaders_.clear();
  path_index_.clear();
}

// Custom shader decorator — forwards extra CSS properties as GLSL uniforms

struct ParamShaderData {
  Rml::Geometry geometry;
  Rml::CompiledShader shader;
  Rml::Dictionary instance_uniforms;
  Rml::Element* element = nullptr; // for cleanup in ReleaseElementData
};

ParamShaderDecorator::ParamShaderDecorator(Rml::String path, float intensity)
    : path_(std::move(path)), intensity_(intensity) {}

ParamShaderDecorator::~ParamShaderDecorator() {}

Rml::DecoratorDataHandle ParamShaderDecorator::GenerateElementData(
    Rml::Element *element, Rml::BoxArea paint_area) const {
  auto *render_manager = element->GetRenderManager();
  if (!render_manager) return INVALID_DECORATORDATAHANDLE;

  Rml::RenderBox render_box = element->GetRenderBox(paint_area);
  Rml::Vector2f dimensions = render_box.GetFillSize();

  // Build params: path + dimensions + custom properties
  Rml::Dictionary params;
  params["value"] = Rml::Variant(path_);
  params["dimensions"] = Rml::Variant(dimensions);
  params["_intensity"] = Rml::Variant(intensity_);

  Rml::CompiledShader shader =
      render_manager->CompileShader("shader", params);
  if (!shader) return INVALID_DECORATORDATAHANDLE;

  Rml::Mesh mesh;
  const auto &computed = element->GetComputedValues();
  Rml::byte alpha = Rml::byte(computed.opacity() * 255.f);
  Rml::MeshUtilities::GenerateBackground(
      mesh, render_box, Rml::ColourbPremultiplied(alpha, alpha));

  Rml::Vector2f offset = render_box.GetFillOffset();
  for (auto &v : mesh.vertices)
    v.tex_coord = (v.position - offset) / dimensions;

  auto *data = new ParamShaderData{
      render_manager->MakeGeometry(std::move(mesh)), std::move(shader)};
  data->element = element;

  return reinterpret_cast<Rml::DecoratorDataHandle>(data);
}

void ParamShaderDecorator::ReleaseElementData(
    Rml::DecoratorDataHandle handle) const {
  auto *data = reinterpret_cast<ParamShaderData *>(handle);
  if (data->element)
    g_hover_start_times.erase(data->element);
  delete data;
}

void ParamShaderDecorator::RenderElement(
    Rml::Element *element,
    Rml::DecoratorDataHandle handle) const {
  auto *data = reinterpret_cast<ParamShaderData *>(handle);

  // Start with per-instance static uniforms
  g_current_instance_uniforms = data->instance_uniforms;

  // Decide _startTime: reset on hover, or continuous for data-shader-continuous elements
  float now = static_cast<float>(Rml::GetSystemInterface()->GetElapsedTime());
  Rml::String continuous_attr = element->GetAttribute("data-shader-continuous", Rml::String(""));
  bool continuous = (continuous_attr == "true" || continuous_attr == "1");

  if (continuous) {
    // Fixed global start time — animation never resets on hover
    static float global_start = now;
    g_current_instance_uniforms["_startTime"] = Rml::Variant(global_start);
  } else {
    // Captured once per hover — animation resets on every hover
    auto [it, inserted] = g_hover_start_times.try_emplace(element, now);
    g_current_instance_uniforms["_startTime"] = Rml::Variant(it->second);
  }

  // Merge per-frame uniforms (set from Lua) on top
  auto itu = g_frame_uniforms.find(element);
  if (itu != g_frame_uniforms.end()) {
    for (const auto &[kv, v] : itu->second)
      g_current_instance_uniforms[kv] = v;
  }

  data->geometry.Render(element->GetAbsoluteOffset(Rml::BoxArea::Border), {},
                         data->shader);

  g_current_instance_uniforms.clear();
}

ParamShaderDecoratorInstancer::ParamShaderDecoratorInstancer() {
  ids_.path =
      RegisterProperty("path", Rml::String()).AddParser("string").GetId();
  ids_.intensity =
      RegisterProperty("intensity", "1.0").AddParser("number").GetId();
  RegisterShorthand("decorator", "path, intensity",
                    Rml::ShorthandType::FallThrough);
}

ParamShaderDecoratorInstancer::~ParamShaderDecoratorInstancer() {}

Rml::SharedPtr<Rml::Decorator>
ParamShaderDecoratorInstancer::InstanceDecorator(
    const Rml::String & /*name*/,
    const Rml::PropertyDictionary &properties,
    const Rml::DecoratorInstancerInterface & /*interface_*/) {
  const auto *p_path = properties.GetProperty(ids_.path);
  if (!p_path) return nullptr;
  Rml::String path = p_path->Get<Rml::String>();

  float intensity = 1.0f;
  if (const auto *p_intensity = properties.GetProperty(ids_.intensity))
    intensity = p_intensity->Get<float>();

  return Rml::MakeShared<ParamShaderDecorator>(std::move(path), intensity);
}

// LOVE → RmlUi key mapping

Rml::Input::KeyIdentifier love_key_to_rml(const std::string &key) {
  static const std::unordered_map<std::string, Rml::Input::KeyIdentifier>
      key_map = {
          {"space", Rml::Input::KI_SPACE},
          {"backspace", Rml::Input::KI_BACK},
          {"tab", Rml::Input::KI_TAB},
          {"return", Rml::Input::KI_RETURN},
          {"escape", Rml::Input::KI_ESCAPE},
          {"delete", Rml::Input::KI_DELETE},
          {"insert", Rml::Input::KI_INSERT},
          {"home", Rml::Input::KI_HOME},
          {"end", Rml::Input::KI_END},
          {"pageup", Rml::Input::KI_PRIOR},
          {"pagedown", Rml::Input::KI_NEXT},
          {"up", Rml::Input::KI_UP},
          {"down", Rml::Input::KI_DOWN},
          {"left", Rml::Input::KI_LEFT},
          {"right", Rml::Input::KI_RIGHT},
          {"lshift", Rml::Input::KI_LSHIFT},
          {"rshift", Rml::Input::KI_RSHIFT},
          {"lctrl", Rml::Input::KI_LCONTROL},
          {"rctrl", Rml::Input::KI_RCONTROL},
          {"lalt", Rml::Input::KI_LMENU},
          {"ralt", Rml::Input::KI_RMENU},
          {"capslock", Rml::Input::KI_CAPITAL},
          {"numlock", Rml::Input::KI_NUMLOCK},
          {"scrolllock", Rml::Input::KI_SCROLL},
          {"f1", Rml::Input::KI_F1},
          {"f2", Rml::Input::KI_F2},
          {"f3", Rml::Input::KI_F3},
          {"f4", Rml::Input::KI_F4},
          {"f5", Rml::Input::KI_F5},
          {"f6", Rml::Input::KI_F6},
          {"f7", Rml::Input::KI_F7},
          {"f8", Rml::Input::KI_F8},
          {"f9", Rml::Input::KI_F9},
          {"f10", Rml::Input::KI_F10},
          {"f11", Rml::Input::KI_F11},
          {"f12", Rml::Input::KI_F12},
      };

  auto it = key_map.find(key);
  if (it != key_map.end()) {
    return it->second;
  }

  // Handle single character keys (a-z, 0-9)
  if (key.length() == 1) {
    char c = key[0];
    if (c >= 'a' && c <= 'z') {
      return (Rml::Input::KeyIdentifier)((int)Rml::Input::KI_A + (c - 'a'));
    }
    if (c >= '0' && c <= '9') {
      return (Rml::Input::KeyIdentifier)((int)Rml::Input::KI_0 + (c - '0'));
    }
  }

  return Rml::Input::KI_UNKNOWN;
}

// RmlUi render frame — context switching + rendering

// AssetsFileInterface implementation

Rml::FileHandle AssetsFileInterface::Open(const Rml::String &path) {
  std::string full = Resolve(path);
  FILE *fp = fopen(full.c_str(), "rb");
  return (Rml::FileHandle)fp;
}

void AssetsFileInterface::Close(Rml::FileHandle file) {
  if (file)
    fclose((FILE *)file);
}

size_t AssetsFileInterface::Read(void *buffer, size_t size,
                                  Rml::FileHandle file) {
  return fread(buffer, 1, size, (FILE *)file);
}

bool AssetsFileInterface::Seek(Rml::FileHandle file, long offset,
                                int origin) {
  return fseek((FILE *)file, offset, origin) == 0;
}

size_t AssetsFileInterface::Tell(Rml::FileHandle file) {
  return ftell((FILE *)file);
}

std::string AssetsFileInterface::Resolve(const Rml::String &path) const {
  if (path.empty() || path[0] == '/')
    return path;
  return g_asset_root + path;
}


void rmlui_render_frame(float dt) {
  if (!g_window || !g_rmlui_gl_context)
    return;

  try {
    glFlush();

    // GPU-only framebuffer capture and update RmlUi context/viewport every frame.
    {
      static int last_w = 0, last_h = 0;
      int cur_w = 0, cur_h = 0;
      SDL_GetWindowSize(g_window, &cur_w, &cur_h);
      if ((cur_w != last_w || cur_h != last_h) && cur_w > 0 && cur_h > 0) {
        last_w = cur_w;
        last_h = cur_h;
        RmlUi::Get().OnWindowResized(cur_w, cur_h);
      }
    }

    // GPU-only framebuffer capture — reallocate on resize
    {
      int w = 0, h = 0;
      SDL_GetWindowSize(g_window, &w, &h);
      if (w > 0 && h > 0) {
        static GLuint capture_tex = 0;
        static int tex_w = 0, tex_h = 0;
        if (!capture_tex || w != tex_w || h != tex_h) {
          if (capture_tex) glDeleteTextures(1, &capture_tex);
          glGenTextures(1, &capture_tex);
          glBindTexture(GL_TEXTURE_2D, capture_tex);
          glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA,
                       GL_UNSIGNED_BYTE, nullptr);
          glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
          glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
          glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
          glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
          tex_w = w; tex_h = h;
        }

        glBindTexture(GL_TEXTURE_2D, capture_tex);
        glCopyTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 0, 0, w, h);
        glBindTexture(GL_TEXTURE_2D, 0);
        (void)glGetError();

        RmlUi::Get().SetBackgroundTexture(capture_tex, w, h);
      }
    }

    // Comprehensively save LOVE's GL state before RmlUi modifies it on
    // the same context.  The GL3 renderer's BeginFrame/EndFrame only save
    // and restore a subset (viewport, scissor, blend, stencil, enables).
    // Everything else must be handled here to prevent LOVE from breaking.
    GLint saved_vao = 0, saved_program = 0,
          saved_array_buf = 0, saved_elem_buf = 0,
          saved_active_tex = 0, saved_tex_2d = 0,
          saved_read_fbo = 0, saved_draw_fbo = 0,
          saved_depth_func = 0, saved_depth_mask = 0,
          saved_pack_buf = 0, saved_unpack_buf = 0,
          saved_uniform_buf = 0, saved_sampler = 0,
          saved_poly_mode[2] = {0,0},
          saved_sample_alpha = 0;
    glGetIntegerv(GL_VERTEX_ARRAY_BINDING, &saved_vao);
    glGetIntegerv(GL_CURRENT_PROGRAM, &saved_program);
    glGetIntegerv(GL_ARRAY_BUFFER_BINDING, &saved_array_buf);
    glGetIntegerv(GL_ELEMENT_ARRAY_BUFFER_BINDING, &saved_elem_buf);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &saved_active_tex);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &saved_tex_2d);
    glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &saved_read_fbo);
    glGetIntegerv(GL_DRAW_FRAMEBUFFER_BINDING, &saved_draw_fbo);
    glGetIntegerv(GL_DEPTH_FUNC, &saved_depth_func);
    glGetIntegerv(GL_DEPTH_WRITEMASK, &saved_depth_mask);
    glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING, &saved_pack_buf);
    glGetIntegerv(GL_PIXEL_UNPACK_BUFFER_BINDING, &saved_unpack_buf);
    glGetIntegerv(GL_UNIFORM_BUFFER_BINDING, &saved_uniform_buf);
    glGetIntegerv(GL_SAMPLER_BINDING, &saved_sampler);
    glGetIntegerv(GL_POLYGON_MODE, saved_poly_mode);
    glGetIntegerv(GL_SAMPLE_ALPHA_TO_COVERAGE, &saved_sample_alpha);

    RmlUi::Get().UpdateMousePosition();
    RmlUi::Get().Update(dt);
    RmlUi::Get().Render();

    glFlush();

    // Restore LOVE's GL state after RmlUi's EndFrame restored its subset.
    // Framebuffer bindings must be restored first so subsequent state
    // changes affect the correct render target.
    glBindFramebuffer(GL_READ_FRAMEBUFFER, (GLuint)saved_read_fbo);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, (GLuint)saved_draw_fbo);
    glActiveTexture((GLenum)saved_active_tex);
    glBindTexture(GL_TEXTURE_2D, (GLuint)saved_tex_2d);
    glBindSampler(0, (GLuint)saved_sampler);
    glBindVertexArray((GLuint)saved_vao);
    glUseProgram((GLuint)saved_program);
    glBindBuffer(GL_ARRAY_BUFFER, (GLuint)saved_array_buf);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, (GLuint)saved_elem_buf);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, (GLuint)saved_pack_buf);
    glBindBuffer(GL_PIXEL_UNPACK_BUFFER, (GLuint)saved_unpack_buf);
    glBindBuffer(GL_UNIFORM_BUFFER, (GLuint)saved_uniform_buf);
    glDepthFunc((GLenum)saved_depth_func);
    glDepthMask((GLboolean)saved_depth_mask);
    glPolygonMode(GL_FRONT_AND_BACK, (GLenum)saved_poly_mode[0]);
    if (saved_sample_alpha)
      glEnable(GL_SAMPLE_ALPHA_TO_COVERAGE);
    else
      glDisable(GL_SAMPLE_ALPHA_TO_COVERAGE);

  } catch (const std::exception &e) {
    std::cerr << "Exception in rmlui_render_frame: " << e.what()
              << std::endl;
  } catch (...) {
    std::cerr << "Exception in rmlui_render_frame" << std::endl;
  }
}

void rmlui_standalone_loop() {
  auto last_time = std::chrono::steady_clock::now();

  while (true) {
    // Process SDL events
    SDL_Event event;
    while (SDL_PollEvent(&event)) {
      Rml::Context *ctx = RmlUi::Get().GetContext();
      switch (event.type) {
      case SDL_EVENT_QUIT:
      case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        return;
      case SDL_EVENT_WINDOW_RESIZED:
        {
          int new_w = event.window.data1;
          int new_h = event.window.data2;
          RmlUi::Get().OnWindowResized(new_w, new_h);
        }
        break;
      case SDL_EVENT_MOUSE_MOTION:
        if (ctx)
          ctx->ProcessMouseMove((int)(event.motion.x + 0.5f), (int)(event.motion.y + 0.5f), 0);
        break;
      case SDL_EVENT_MOUSE_BUTTON_DOWN:
        if (ctx) {
          ctx->ProcessMouseMove((int)(event.button.x + 0.5f), (int)(event.button.y + 0.5f), 0);
          ctx->ProcessMouseButtonDown(event.button.button - 1, 0);
        }
        break;
      case SDL_EVENT_MOUSE_BUTTON_UP:
        if (ctx) {
          ctx->ProcessMouseMove((int)(event.button.x + 0.5f), (int)(event.button.y + 0.5f), 0);
          ctx->ProcessMouseButtonUp(event.button.button - 1, 0);
        }
        break;
      case SDL_EVENT_KEY_DOWN:
        if (event.key.key == SDLK_ESCAPE) return;
        if (ctx) {
          Rml::Input::KeyIdentifier rmlui_key =
              (Rml::Input::KeyIdentifier)event.key.key;
          ctx->ProcessKeyDown(rmlui_key, 0);
        }
        break;
      case SDL_EVENT_KEY_UP:
        if (ctx) {
          Rml::Input::KeyIdentifier rmlui_key =
              (Rml::Input::KeyIdentifier)event.key.key;
          ctx->ProcessKeyUp(rmlui_key, 0);
        }
        break;
      case SDL_EVENT_TEXT_INPUT:
        if (ctx)
          ctx->ProcessTextInput(event.text.text);
        break;
      default:
        break;
      }
    }

    // Frame timing
    auto now = std::chrono::steady_clock::now();
    float dt = std::chrono::duration<float>(now - last_time).count();
    last_time = now;

    // Render RmlUi on its own GL context
    SDL_GL_MakeCurrent(g_window, g_rmlui_gl_context);
    glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    RmlUi::Get().UpdateMousePosition();
    RmlUi::Get().Update(dt);
    RmlUi::Get().Render();
    SDL_GL_SwapWindow(g_window);

    // Hot restart via file watcher
    {
      std::string changed;
      while (g_file_watcher.poll(changed)) {
        std::cout << "\xF0\x9F\x94\x84 " << changed
                  << " \u2014 restarting (standalone)\n";
        g_hot_restart_pending = true;
        return;
      }
    }

    // Frame cap
    auto frame_end = std::chrono::steady_clock::now();
    double elapsed_ms = std::chrono::duration<double, std::milli>(
        frame_end - now).count();
    constexpr double TARGET_MS = 1000.0 / 60.0;
    if (elapsed_ms < TARGET_MS) {
      std::this_thread::sleep_for(
          std::chrono::duration<double, std::milli>(TARGET_MS - elapsed_ms));
    }
  }
}
