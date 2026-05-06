# LÖVE + RmlUi Integration Notes

## Project Overview

Integrating RmlUi as a UI overlay on top of LÖVE 2D (v12, pre-release), using **separate OpenGL contexts** for each via SDL3. LÖVE is used as a library (no standalone binary). Exclusively C++ and Lua.

**Hardware:** MacBook Air M1, macOS 15.7.4, OpenGL 4.1 (Metal translation layer)

## Architecture

### Two GL Contexts, One Window

The key insight: **each OpenGL context has its own complete state machine** (VAOs, VBOs, shader programs, FBO bindings, texture bindings, buffer bindings — everything). By giving LÖVE and RmlUi separate contexts, they can never corrupt each other's GL state.

Both contexts render to the same SDL window's FBO 0 (system backbuffer). The sequence per frame:

```
LOVE Main Loop:
  love.event.pump()
  for each event: love.handlers[name](args...)
    └─ handler hooks: forward to RmlUi → original LOVE handler (no GL state mgmt)
  love.update(dt)
  love.draw()                                    ← user's draw function, unmodified
  love.graphics.present()                        ← present hook
    └─ flushBatchedDraws()                       ← LÖVE renders to FBO 0 (LÖVE context)
    └─ SDL_GL_MakeCurrent(window, rmlui_ctx)     ← switch contexts
    └─ RmlUi::Update() + RmlUi::Render()         ← RmlUi overlays on FBO 0 (RmlUi context)
    └─ SDL_GL_MakeCurrent(window, love_ctx)      ← switch back
    └─ _orig_present()                           ← endPass + nextFrame + swap (single swap)
```

### Why this works

1. **FBO 0 is the same physical backbuffer** regardless of which context is current — both contexts are on the same SDL window
2. **`glFinish()` before each context switch** — On macOS, the OpenGL → Metal translation layer creates an **independent Metal command queue per GL context**. Without explicit synchronization, GPU execution across queues is undefined, so `glFinish()` forces all commands from one context to complete before the other starts
3. **RmlUi's renderer clears to `(0,0,0,0)`** and uses premultiplied alpha blending — transparent pixels let LÖVE show through
4. **One swap at the end** shows the composited result with no flicker

### Frame Flow

```
       LÖVE context current          RmlUi context current
       ─────────────────────          ─────────────────────
       
       handlers → update → draw
       ─────────────────────
       flushBatchedDraws()
       (renders to FBO 0)
                                    ── SDL_GL_MakeCurrent ──►
                                                              RmlUi::Update()
                                                              RmlUi::Render()
                                                                ├─ BeginFrame (clear to 0,0,0,0)
                                                                ├─ context->Render() (to internal FBO)
                                                                └─ EndFrame (blit internal FBO to FBO 0 at panel position)
                                    ◄── SDL_GL_MakeCurrent ───
       _orig_present()
       (endPass + swap)
       ─────────────────────
```

### Key C++ Functions

- **`rmlui_render_frame()`** — Switches to RmlUi's context, calls Update + Render, switches back. No GL state save/restore — the context switch handles everything.
- **Present hook** — C function replacing `love.graphics.present`. Does: flushLÖVE → `rmlui_render_frame()` → `_orig_present`.

## Why Separate Contexts Eliminate All State Workarounds

Every GL state corruption issue from the previous single-context approach is automatically solved because each context has its own state machine:

| Issue (Single Context) | With Separate Contexts |
|---|---|
| RmlUi calls `glUseProgram()` → LÖVE's `Shader::current` tracking wrong | **Context has its own `GL_CURRENT_PROGRAM`** — LÖVE's shader is untouched |
| RmlUi changes `GL_VIEWPORT` | **Context has its own viewport** |
| RmlUi binds its own VBO/IBO → LÖVE's buffer cache stale | **Context has its own `GL_ARRAY_BUFFER` / `GL_ELEMENT_ARRAY_BUFFER`** |
| RmlUi binds texture to unit 0 → LÖVE skips binding | **Context has its own texture bindings** |
| RmlUi unbinds VAO → LÖVE gets `GL_INVALID_OPERATION` | **Context has its own `GL_VERTEX_ARRAY_BINDING`** |
| RmlUi changes FBO binding | **Context has its own FBO bindings** |
| RmlUi creates GL resources → macOS Metal invalidates LÖVE's persistent buffer mappings (needed `GLAD_ARB_buffer_storage = GL_FALSE`) | **Persistent mappings are per-context** — no conflict, hack removed |
| `exf.run()` overwrites `love.draw` → draw wrapper bypassed, shader not restored | **No draw wrapper needed** — LÖVE's context has correct state regardless |

## Eliminated Code (~125 lines removed)

The following functions and workarounds were removed entirely:

| Code | Reason |
|---|---|
| `restore_love_default_shader()` | Context has own shader state |
| `g_backup_vao` / `get_current_vao()` | Context has own VAO state |
| GL state save/restore in `rmlui_render_frame()` (viewport, buffers, tex unit 0) | Context switch handles everything |
| GL state save/restore in `RmlUi::Render()` (VAO, program, FBOs) | Context switch handles everything |
| `l_draw_and_composite()` | No shader/VAO to restore before draw |
| `install_draw_wrapper()` + metatable proxy | No wrapper to protect |
| `l_rmlui_bind_vao()` + `_rmlui_bind_vao()` calls in Lua hooks | Context has own VAO state |
| `GLAD_ARB_buffer_storage = GL_FALSE` | Context isolation prevents mapping invalidation |

## What Remains

1. **Input forwarding** — Still forward mouse/keyboard events from LÖVE to RmlUi, but with `no GL calls` (just pure event routing)
2. **Present hook** — Still intercept `love.graphics.present`, but simplified to flush → context switch → RmlUi → context switch → present
3. **Context creation** — ~10 lines in `love_run()` to create the second context

## Transparent Overlay Details

RmlUi's RenderInterface_GL3 already handles transparent compositing correctly:

- `BeginFrame()` clears its internal FBO to `(0, 0, 0, 0)` via `glClearColor(0, 0, 0, 0)`
- `EndFrame()` draws the rendered UI to FBO 0 using `GL_ONE, GL_ONE_MINUS_SRC_ALPHA` blending (premultiplied alpha)
- The viewport is set to the panel area (or fullscreen), so only that region is modified
- Transparent pixels: `result = (0,0,0,0)*1 + dst*(1-0) = dst` → LÖVE shows through
- UI pixels: `result = src*1 + dst*(1-src.a)` → button with proper blending

For UI elements anywhere on the screen (e.g., a button in the top-right corner), set the RmlUi viewport to cover the full window instead of a panel area. Then most of the screen will be transparent (showing LÖVE) except where RmlUi elements are drawn.

## Context Creation

In `love_run()`, after LÖVE's boot coroutine yields:
```cpp
g_window = (SDL_Window *)w->getHandle();
g_love_gl_context = SDL_GL_GetCurrentContext();

// Create second context for RmlUi (same window → same FBO 0)
g_rmlui_gl_context = SDL_GL_CreateContext(g_window);

// Init RmlUi in its own context
SDL_GL_MakeCurrent(g_window, g_rmlui_gl_context);
RmlUi::Get().Init(width, height, "./assets");
RmlUi::Get().SetPanelViewport(panel_w, panel_h, panel_x, panel_y);
RmlUi::Get().LoadDocument("assets/index.rml");

// Switch back to LÖVE's context
SDL_GL_MakeCurrent(g_window, g_love_gl_context);
```

## File Reference

- **`src/love.cpp`** — Main loop, boot handling, context management, present hook, input hooks
- **`src/rmlui.cpp`** — RmlUi lifecycle, Lua bindings, event forwarding
- **`src/rmlui.h`** — RmlUi class, event listener, system interface
- **`src/main.cpp`** — Entry point
- **`assets/index.rml`** — RmlUi document
- **`assets/style.rcss`** — RmlUi styling
- **`assets/main.lua`** — LÖVE game script

## Testing Checklist

- [ ] RmlUi button visible and interactive
- [ ] LÖVE menu renders behind RmlUi panel
- [ ] No flicker (single swap)
- [ ] Clicking an example runs it with RmlUi button visible
- [ ] Escape returns to menu with RmlUi button visible
- [ ] Multiple example transitions don't crash
- [ ] RmlUi button hover/click works
- [ ] Viewcode example shows file contents (not main.lua)
- [ ] Examples with images render correctly every frame
- [ ] Examples with fonts render correctly
- [ ] No "GLD_TEXTURE_INDEX_2D is unloadable" warnings
- [ ] Clean exit (no SIGSEGV)
