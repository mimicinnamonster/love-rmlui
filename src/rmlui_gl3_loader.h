// Custom OpenGL 3.3 loader for RmlUi that uses LOVE's already-loaded GL function pointers.
// This is used via RMLUI_GL3_CUSTOM_LOADER so RmlUi_Renderer_GL3.cpp uses LOVE's glad
// instead of loading its own (which can conflict on macOS with SDL3/SDL_GL_GetProcAddress).
//
// LOVE's glad wraps all types and functions in namespace glad { }.
// We use 'using namespace glad;' to bring them into global scope where RmlUi expects them.

#ifndef RMLUI_GL3_LOVE_LOADER_H
#define RMLUI_GL3_LOVE_LOADER_H

#include "glad.hpp"
#include "gladfuncs.hpp"

// LOVE's glad puts everything in the glad:: namespace.
// RmlUi expects all GL types and functions in the global namespace.
using namespace glad;

#endif // RMLUI_GL3_LOVE_LOADER_H
