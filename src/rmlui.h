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

class ParamShaderDecoratorInstancer;

// Global asset root directory — all relative paths resolve under this.
// Defaults to "./". Pass as CLI arg:  ./love_rmlui <path>
// Normalised with trailing slash.
extern std::string g_asset_root;

// Custom FileInterface that assumes all paths are relative to g_asset_root.
// Absolute paths (starting with /) are passed through unchanged.
class AssetsFileInterface : public Rml::FileInterface {
public:
  Rml::FileHandle Open(const Rml::String &path) override;
  void Close(Rml::FileHandle file) override;
  size_t Read(void *buffer, size_t size, Rml::FileHandle file) override;
  bool Seek(Rml::FileHandle file, long offset, int origin) override;
  size_t Tell(Rml::FileHandle file) override;

private:
  std::string Resolve(const Rml::String &path) const;
};

class RmlUi : public Rml::SystemInterface {
public:
  static RmlUi &Get() {
    static RmlUi instance;
    return instance;
  }

  void Init(int width, int height, lua_State *L);
  void Update(float dt);
  void Render();
  void OnWindowResized(int w, int h);

  // Expose the context for standalone rendering (no LOVE).
  Rml::Context* GetContext() const { return context; }

  // Pass captured background to seed RmlUi's layer 0 before UI renders.
  void SetBackgroundTexture(unsigned int tex_id, int screen_w, int screen_h);

  // Clean shutdown so the app can be re-initialised (hot restart).
  // Destroys the context and renderer.
  void Shutdown();

  // Full cleanup for in-process restart.  Calls Rml::Shutdown() to properly
  // reset all RmlUi state including the Lua plugin (g_L = nullptr), then the
  // next Init() call re-initialises everything fresh.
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

  bool shutdown_done_ = false;

  // Custom shader decorator instancer, created fresh on each Init() cycle
  // so its internal PropertyDefinition parser pointers stay in sync with
  // the StyleSheetSpecification (re-created by Rml::Initialise()).
  ParamShaderDecoratorInstancer* param_shader_instancer_ = nullptr;

  // Custom file interface that resolves relative paths under g_asset_root
  AssetsFileInterface assets_file_interface_;
};

/// Register the "rmlui" module preloader (package.preload["rmlui"]).
void rmlui_init(lua_State *L);

/// Renders the RmlUi overlay on LOVE's GL context every frame.
void rmlui_render_frame(float dt);

/// Run a standalone RmlUi event loop (no LOVE).
void rmlui_standalone_loop();

// Custom renderer — extends the GL3 backend to support runtime GLSL loading
// via the  shader("file.glsl")  decorator in RCSS.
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

// Custom shader decorator — like RmlUi's built-in shader decorator but
// forwards extra CSS properties (intensity, etc.) as shader uniforms.
// Usage:  decorator: shader("path.glsl" <intensity>);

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
