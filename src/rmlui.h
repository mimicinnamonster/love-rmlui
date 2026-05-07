#pragma once

#include "RmlUi_Renderer_GL3.h"
#include <RmlUi/Core.h>

extern "C" {
#include <lauxlib.h>
#include <lua.h>
#include <lualib.h>
}

#include <string>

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

  // SystemInterface overrides
  double GetElapsedTime() override;
  void SetMouseCursor(const Rml::String &cursor_name) override;

private:
  RmlUi() = default;
  ~RmlUi() = default;

  Rml::Context *context = nullptr;
  RenderInterface_GL3 *renderer = nullptr;
  int screen_height = 600;
};

/// Register the "rmlui" module preloader (package.preload["rmlui"]).
/// Does NOT create any windows or initialise RmlUi — that happens lazily
/// when Lua code calls rmlui_init() / _rmlui_ensure_subsystem().
void rmlui_init(lua_State *L);

/// Lazily initialise the RmlUi subsystem: ensures the SDL window exists
/// (calls sdl_get_window), creates the RmlUi renderer + context, installs
/// input wrappers.  Idempotent — safe to call multiple times.
void rmlui_ensure_subsystem(lua_State *L);

/// Register C utility functions into the Lua state (e.g. love_key_to_rml).
void rmlui_register_utils(lua_State *L);
