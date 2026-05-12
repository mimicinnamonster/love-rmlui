#pragma once

#include "RmlUi_Renderer_GL3.h"
#include <RmlUi/Core.h>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
}

#include <string>
#include <unordered_map>
#include <vector>

class RmlUi : public Rml::SystemInterface {
public:
  static RmlUi &Get() {
    static RmlUi instance;
    return instance;
  }

  void Init(int width, int height, lua_State *L);
  void Update(float dt);
  void Render();
  void SetPanelViewport(int w, int h, int offset_x, int offset_y);

  // Pass captured background to seed RmlUi's layer 0 before UI renders.
  void SetBackgroundTexture(unsigned int tex_id, int screen_w, int screen_h);

  // Query idle / animation state from RmlUi context.
  // Returns delay until next required update (0 = animate now, large value = idle).
  double GetNextUpdateDelay() const;
  // Returns true if the mouse is currently over an RmlUi element.
  bool IsMouseInteracting() const;

  // Create a tiny HUD overlay for the FPS counter (top-left corner).
  void InitFpsOverlay();
  // Update the FPS label text — call once per frame from the event loop.
  // Pass 0 to hide it, or the current frames-per-second value.
  void UpdateFpsOverlay(int fps);

  // Clean shutdown so the app can be re-initialised (hot restart).
  // Destroys the context and renderer, resets the FPS overlay pointer.
  void Shutdown();

  // Lightweight cleanup for in-process restart.  Removes the context and
  // renderer but does NOT call Rml::Shutdown() so decorator instancer
  // registrations survive across cycles.
  void PrepareForRestart();

  // SystemInterface overrides
  double GetElapsedTime() override;
  void SetMouseCursor(const Rml::String &cursor_name) override;

  // Poll the current mouse position from SDL and forward it to the RmlUi
  // context.  Called every frame from rmlui_render_frame to ensure
  // the context always has the latest mouse state (bypassing LOVE's event
  // system which may not generate mousemoved events reliably).
  void UpdateMousePosition();

private:
  RmlUi() = default;
  ~RmlUi() override;

  // Set up the simple passthrough shader used to draw the captured LOVE
  // background into RmlUi's layer 0, so backdrop-filter can see it.
  bool initBackgroundShader();
  void renderBackground();

  Rml::Context *context = nullptr;
  RenderInterface_GL3 *renderer = nullptr;
  int screen_height = 600;

  // Background capture texture (set each frame from LOVE's context)
  unsigned int background_tex = 0;
  int capture_width = 0;
  int capture_height = 0;

  // Simple passthrough shader for drawing the captured texture
  unsigned int bg_program = 0;
  int bg_tex_loc = -1;
  // Fullscreen quad VAO for the background
  unsigned int bg_vao = 0;
  unsigned bg_vbo = 0;

  // FPS overlay document (created once from inline RML)
  Rml::ElementDocument *fps_document = nullptr;

  bool shutdown_done_ = false;

public:
  // Expose the context for standalone rendering (no LOVE).
  Rml::Context* GetContext() const { return context; }
};

/// Register the "rmlui" module preloader (package.preload["rmlui"]).
void rmlui_init(lua_State *L);

/// Full-frame RmlUi overlay render:
///   1. glFlush() — wait for LOVE GPU commands
///   2. Capture LOVE framebuffer to seed RmlUi's layer 0 (for backdrop-filter)
///   3. SDL_GL_MakeCurrent → RmlUi context
///   4. RmlUi::Update() + RmlUi::Render()
///   5. glFlush() — wait for RmlUi GPU commands
///   6. SDL_GL_MakeCurrent → LOVE context
void rmlui_render_frame(float dt);

/// Run a standalone RmlUi event loop (no LOVE).  Renders RmlUi directly on
/// its own GL context, handles SDL events (mouse, keyboard, window close),
/// and polls the file watcher for hot-restart.  Returns when the window is
/// closed or a file change is detected (caller should check restart flag).
void rmlui_standalone_loop();

// ===========================================================================
// Custom renderer — extends the GL3 backend to support runtime GLSL loading
// via the  shader("file.glsl")  decorator in RCSS.
// ===========================================================================
class CustomRenderInterface : public RenderInterface_GL3 {
public:
  ~CustomRenderInterface() override;

  Rml::CompiledShaderHandle CompileShader(const Rml::String &name,
                                          const Rml::Dictionary &parameters) override;
  void RenderShader(Rml::CompiledShaderHandle shader,
                    Rml::CompiledGeometryHandle geometry,
                    Rml::Vector2f translation,
                    Rml::TextureHandle texture) override;
  void ReleaseShader(Rml::CompiledShaderHandle shader) override;

private:
  // The internal geometry layout (matches Gfx::CompiledGeometryData).
  struct GeomData {
    unsigned int vao;
    unsigned int vbo;
    unsigned int ibo;
    int draw_count;
  };

  struct ShaderEntry {
    unsigned int program = 0;
    Rml::Vector2f dimensions;
    Rml::Dictionary parameters;
  };

  std::unordered_map<Rml::CompiledShaderHandle, ShaderEntry> shaders_;
  std::unordered_map<std::string, Rml::CompiledShaderHandle> path_index_;
  Rml::CompiledShaderHandle next_handle_ = 1;

  static const char *kVertSrc;
};

// ===========================================================================
// Custom shader decorator — like RmlUi's built-in shader decorator but
// forwards extra CSS properties (intensity, etc.) as shader uniforms.
// Usage:  decorator: shader("path.glsl" <intensity>);
// ===========================================================================

class ParamShaderDecorator : public Rml::Decorator {
public:
  ParamShaderDecorator(Rml::String path, float intensity);
  ~ParamShaderDecorator() override;

  Rml::DecoratorDataHandle GenerateElementData(Rml::Element *element,
                                               Rml::BoxArea paint_area) const override;
  void ReleaseElementData(Rml::DecoratorDataHandle handle) const override;
  void RenderElement(Rml::Element *element, Rml::DecoratorDataHandle handle) const override;

private:
  Rml::String path_;
  float intensity_;
};

class ParamShaderDecoratorInstancer : public Rml::DecoratorInstancer {
public:
  ParamShaderDecoratorInstancer();
  ~ParamShaderDecoratorInstancer() override;

  Rml::SharedPtr<Rml::Decorator> InstanceDecorator(
      const Rml::String &name, const Rml::PropertyDictionary &properties,
      const Rml::DecoratorInstancerInterface &instancer_interface) override;

private:
  struct PropertyIds {
    Rml::PropertyId path;
    Rml::PropertyId intensity;
  };
  PropertyIds ids_;
};
