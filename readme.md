# love-rmlui

**LÖVE + RmlUi integration** — a C++ framework that embeds the [LÖVE](https://love2d.org) game engine as a library alongside [RmlUi](https://github.com/mikke89/RmlUi), enabling game UIs built with HTML/CSS (RML/RCSS) rendered on top of a LÖVE-powered game world.

This project uses **Lua 5.4**, **LÖVE 12**, and **RmlUi** integrated together with **SDL3** and **OpenGL 3.3 core profile**, sharing GL contexts so both engines can render to the same window.

## Features

- 🎮 **LÖVE as a library** — not standalone; linked as a shared library so you can step through it in a debugger
- 🖼️ **RmlUi UI overlay** — HTML/CSS-based game UIs rendered on top of LÖVE graphics with event routing between the two
- 🎨 **Custom GLSL shader decorators** — write per-element fragment shaders in `.glsl` files, referenced directly from RCSS (`decorator: shader("path.glsl" 0.7)`)
- 🔄 **Hot reload** — file watcher (kqueue on macOS, inotify on Linux) automatically restarts the Lua state on file changes for instant iteration
- ⚡ **Dynamic framerate** — auto-drops from 60 fps to 2 fps when idle, waking instantly on input or animation, saving significant CPU/GPU
- 🧩 **RmlUi Lua bindings** — full access to RmlUi's API from Lua
- 🔗 **Event routing** — LOVE/RmlUi input events are routed through both engines with `StopPropagation` support
- 🧪 **Standalone mode** — RmlUi can run without LÖVE for pure UI applications
- 🪟 **Backdrop-filter support** — LOVE framebuffer is captured and seeded into RmlUi's layer 0 so `backdrop-filter: blur()` works on UI elements

## Building

Requires CMake 3.25+, SDL3, and Homebrew dependencies (OpenAL-soft, FreeType). All other dependencies (Lua 5.4, LÖVE, RmlUi) are fetched automatically via CMake FetchContent.

```bash
mkdir build && cd build && cmake .. && make
```

| Preset   | Description                                    |
|----------|------------------------------------------------|
| `debug`  | Debug build with full debug symbols            |
| `release`| Optimized release build                        |

## Project structure

| Path               | Description                                    |
|--------------------|------------------------------------------------|
| `src/`             | C++ sources (main, love/rmlui/sdl integration) |
| `assets/`          | Game assets, Lua scripts, shaders, UI files    |
| `assets/ui/`       | RmlUi UI documents (RML/RCSS/GLSL)             |
| `assets/game/`     | Game-specific Lua + GLSL shaders               |
| `build/`           | Build output (gitignored)                      |
| `deps/`            | External dependency overrides (gitignored)     |

---

# Idle Detection & Dynamic Framerate

The event loop automatically drops from 60 fps down to 2 fps when the
scene is static, saving significant CPU/GPU on idle UIs and games.

## What is auto-detected (keeps app at 60 fps)

| What                     | How it's detected                                        |
|--------------------------|----------------------------------------------------------|
| **User input**           | Events (mouse, keyboard, touch, etc.) counted in the     |
| (mouse move, click, key) | Lua closure → `_love_has_events = true`                  |
| **RmlUi CSS transitions**| `Context::GetNextUpdateDelay()` returns `0` while a      |
| (`transition: 0.3s`)     | transition is mid-playback                               |
| **RmlUi CSS keyframes**  | Same mechanism — RmlUi calls `RequestNextUpdate(0)`      |
| **RmlUi smooth-scroll**  | during active animations                                 |
| **SDL events between**   | `SDL_HasEvents()` check before sleep                     |
| **frames**               | (non-consuming, catches events that arrived after pump)  |
| **Lua `_love_mark_active()`** | C function writes a C++ flag checked after every frame |

## What requires explicit signaling from Lua

These things happen entirely inside Lua's `love.update()` / `love.draw()`
and cannot be detected from C++ automatically:

| What                    | How to fix                                                |
|-------------------------|-----------------------------------------------------------|
| **Background shader**   | Call `_love_mark_active()` in `love.update()` whenever     |
| (sending `time` uniform)| the shader is active                                      |
| **LOVE video playback** | Call `_love_mark_active()` while `video:isPlaying()`      |
| **Custom tweens/sprites**| Call `_love_mark_active()` when your animation is running |
| **love.timer-based**    | Call `_love_mark_active()` while the timer is active      |
| **animations**          |                                                            |

### Examples

```lua
-- Background shader (assets/game/bg.lua):
function bg.update(dt)
  if shader then
    shader:send("time", love.timer.getTime())
    _love_mark_active()          -- ← keeps app at 60 fps while shader runs
  end
end

--- Video playback:
function love.update(dt)
  if video and video:isPlaying() then
    _love_mark_active()          -- ← keeps app at video framerate
  end
end

--- Custom animation:
local tween = { progress = 0, active = false }
function love.update(dt)
  if tween.active then
    tween.progress = tween.progress + dt
    _love_mark_active()          -- ← keeps app at 60 fps during tween
  end
end
```

> **Note:** `_love_mark_active()` is a lightweight C function that just sets a
> boolean flag — it's safe to call every frame even when no animation is
> running (the flag is consumed once after each frame).

## Default timings

- **Active**: **60 fps** (16.67 ms per frame) while anything is happening
- **Idle**: **2 fps** (500 ms per frame) after 1.5 seconds of no activity
- **Wake**: `SDL_WaitEventTimeout()` during idle sleep — any input (mouse
  move, key press, etc.) wakes the thread immediately for instant response

## Lua configuration

```lua
-- Override active fps (e.g., 30 fps to save battery):
_love_active_fps = 30

-- Override idle fps (e.g., 1 fps for minimal CPU on static pages):
_love_idle_fps = 1

-- Force 60 fps unconditionally (overrides all auto-detection):
_love_keep_active = true
```

## How it works (architecture)

```
┌─ C++ Event Loop ──────────────────────────────────────────────┐
│  1. Sleep (target = 16 ms active, 500 ms idle)                │
│     • Active:  std::this_thread::sleep_for                    │
│     • Idle:    SDL_WaitEventTimeout(500 ms)  ← wakes on input │
│                                                               │
│  2. Call Lua event closure                                    │
│     ↓                                                         │
│     ┌─ Lua closure ───────────────────────────────────────┐   │
│     │  • love.event.pump() + love.event.poll()            │   │
│     │    → counts events → _love_has_events               │   │
│     │  • love.timer.step() → _love_frame_dt               │   │
│     │  • love.update(dt)  ← user calls _love_mark_active()│   │
│     │  • love.draw()                                      │   │
│     │  • love.graphics.present()                          │   │
│     │    → hook: sdl_render_rmlui_frame(dt)               │   │
│     └─────────────────────────────────────────────────────┘   │
│                                                               │
│  3. Check activity signals:                                   │
│     • _love_has_events        (processed events?)             │
│     • g_love_activity_flag    (_love_mark_active() called?)   │
│     • _love_keep_active       (Lua override?)                 │
│     • GetNextUpdateDelay()    (RmlUi animations running?)     │
│     • SDL_HasEvents()         (pending input?)                │
│                                                               │
│  4. If active → reset idle timer, next frame at 60 fps        │
│     If idle for > 1.5s → next frame at 2 fps                  │
└───────────────────────────────────────────────────────────────┘
```
