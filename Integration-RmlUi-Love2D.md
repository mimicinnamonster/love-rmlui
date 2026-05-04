# Integration: RmlUi into LÖVE 2D

## Overview
This document outlines the technical architectural requirements and implementation strategy for integrating **RmlUi** (a C++ HTML/CSS UI library) into the **LÖVE 2D** game framework. 

The goal is to render a reactive, web-like UI on top of the LÖVE game surface without corrupting LÖVE's internal OpenGL state.

## Technical Feasibility
Integration is highly feasible. While mixing two different rendering engines often leads to "state pollution" (where one engine changes OpenGL settings that break the other), RmlUi's `RenderInterface_GL3` provides a robust **State Backup and Restore** mechanism.

### The "Safe Zone" Mechanism
RmlUi manages the OpenGL state by snapshotting the entire GPU state at the start of a frame and restoring it exactly at the end. This creates a "Safe Zone" where RmlUi can operate with its own shaders, blend modes, and buffers without affecting LÖVE's internal state.

---

## Architectural Blueprint

### 1. The Bridge Layer (The "Glue")
Since LÖVE is a Lua environment and RmlUi is C++, a bridge is required.
- **Recommendation:** Implement as a C++ shared library (`.so`/`.dll`) loaded via **LuaJIT FFI**.
- **Responsibility:** This layer manages the lifecycle of the `Rml::Context` and `RenderInterface_GL3`, and translates Lua calls into C++ method invocations.

### 2. Rendering Pipeline
RmlUi is a Retained Mode UI library. It maintains a DOM and only regenerates geometry when necessary.

**The Lifecycle in `love.draw()`:**
To ensure stability, the UI must be rendered within the "Safe Zone" provided by the GL3 renderer:

```lua
function love.draw()
    -- 1. Render Game World
    -- LÖVE handles all state here.
    render_game_world()

    -- 2. Enter Safe Zone (LÖVE -> RmlUi)
    -- Calls RenderInterface_GL3::BeginFrame()
    -- Backs up GL viewport, blend modes, stencil, and depth state.
    rmlui.begin_frame() 

    -- 3. UI Render
    -- Calls Rml::Context::Render()
    -- RmlUi uses its own shaders and buffers to draw the UI.
    rmlui.render() 

    -- 4. Exit Safe Zone (RmlUi -> LÖVE)
    -- Calls RenderInterface_GL3::EndFrame()
    -- Restores the OpenGL state exactly as LÖVE left it.
    rmlui.end_frame() 
end
```

### 3. Integration Patterns: Mesh Bridge vs. Raw GL Bridge
Two patterns were analyzed for integrating C++ UI libraries into LÖVE:

| Feature | Native Mesh Bridge (e.g., `love-imgui`) | Raw GL Bridge (RmlUi GL3) |
| :--- | :--- | :--- |
| **Approach** | Converts UI geometry to `love.graphics.newMesh`. | Calls OpenGL commands directly (`glDrawElements`). |
| **State** | Uses LÖVE's state management. | Uses an internal state backup/restore system. |
| **Portability** | Works across LÖVE backends (Vulkan/Metal). | Bound to OpenGL 3.3+. |
| **Complexity** | High implementation effort (manual bridging). | Low effort (reuse existing GL3 backend). |
| **Performance** | Optimized for LÖVE's draw call batching. | Optimized for raw GPU throughput. |

**Verdict:** For RmlUi, the **Raw GL Bridge** via `RenderInterface_GL3` is recommended due to the built-in state management.

### 4. Texture Bridging & Alpha Blending
To avoid duplicating image data in memory, RmlUi should use LÖVE's existing GPU textures.
- **Mechanism:** Every `love.graphics.newImage` object in LÖVE's C++ core holds a `GLuint` handle. Override `RenderInterface::LoadTexture` to accept these handles directly.
- **Alpha Blending:** RmlUi uses **premultiplied alpha**. 
  - In LÖVE, ensure compatible blend modes are used: `love.graphics.setBlendMode("alpha", "premultiplied")`.
  - `RenderInterface_GL3` handles this internally via `glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA)`.

### 5. System Interface Implementation
A custom `Rml::SystemInterface` must be implemented to bridge RmlUi's system needs to LÖVE's APIs.
- **Time:** `GetElapsedTime()` $\rightarrow$ `love.timer.getTime()`
- **Cursors:** `SetMouseCursor()` $\rightarrow$ `love.mouse.set_cursor()`
- **Logging:** `LogMessage()` $\rightarrow$ LÖVE `print()` or a dedicated log file.

### 6. Input Translation
LÖVE's event-driven input must be translated into RmlUi events.
- **Mouse:** `love.mousemoved(x, y)` $\rightarrow$ `Rml::MouseEvent(x, y, GotMouseMove)`
- **Keyboard:** `love.textinput(t)` $\rightarrow$ `Rml::Context::ProcessTextInput(t)`
- **Capture:** Always check `Rml::Context::GetWantCaptureMouse()` before passing events to the game logic.

---

## Source Code Knowledge Map

### RmlUi (C++)
| File | Role | Key Method/Class |
| :--- | :--- | :--- |
| `RenderInterface.h` | Abstract Render API | `CompileGeometry`, `RenderGeometry` |
| `SystemInterface.h` | Abstract System API | `GetElapsedTime`, `SetMouseCursor` |
| `RmlUi_Renderer_GL3.cpp` | OpenGL 3 Implementation | `BeginFrame` (Backup), `EndFrame` (Restore) |
| `RmlUi_Renderer_GL3.h` | OpenGL 3 Header | `RenderInterface_GL3` class |

### LÖVE (C++)
| File | Role | Key Concept |
| :--- | :--- | :--- |
| `src/modules/graphics/opengl/Graphics.cpp` | OpenGL Core | OpenGL context management |
| `src/modules/graphics/opengl/Texture.h` | Texture Management | `GLuint` handle access via `getHandle()` |

---

## Implementation Roadmap
1. **Phase 1: Minimal Glue.** Create a C++ project linking `RmlUi` and `RmlUi_Renderer_GL3`. Expose `init()`, `update()`, and `render()` via `extern "C"`.
2. **Phase 2: State Integration.** Implement the `love.draw()` loop using the `begin_frame()` $\rightarrow$ `render()` $\rightarrow$ `end_frame()` ritual.
3. **Phase 3: System Bridge.** Implement `SystemInterface` for time and cursor support.
4. **Phase 4: Texture Bridge.** Implement a method to pass LÖVE `Image` (GLuint) handles to RmlUi.
5. **Phase 5: File Interface.** Implement a custom `Rml::FileInterface` to read `.rml` and `.rcss` files from the LÖVE filesystem/package.

## Potential Pitfalls
- **Coordinate Systems:** LÖVE and RmlUi both use top-left (0,0), but OpenGL typically uses bottom-left. Ensure `VerticallyFlipped` logic in `RenderInterface_GL3` is correctly aligned with LÖVE's viewport.
- **FBO Conflicts:** RmlUi creates its own framebuffers for layers. Ensure these do not conflict with LÖVE's `Canvas` system.
- **State Leaks:** If `EndFrame()` is not called (e.g., due to a Lua error), the OpenGL state will remain corrupted, causing LÖVE's rendering to break. Wrap the UI call in `pcall` if necessary.
