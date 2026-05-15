#include <execinfo.h>
#include <iostream>
#include <signal.h>
#include <string>
#include <unistd.h>

#include "love.h"
#include "rmlui.h"
#include "sdl.h"
#include "hotreload.h"

void crash_handler(int sig) {
  void *array[32];
  size_t size = backtrace(array, 32);
  fprintf(stderr, "\nSignal %d:\n", sig);
  backtrace_symbols_fd(array, size, STDERR_FILENO);
  _exit(1);
}

/// Normalise an asset root path: ensure trailing '/'.
static std::string normalise_path(const char *raw) {
  std::string p = raw ? raw : "./";
  if (p.empty())
    p = "./";
  // If it's just a bare directory name like "assets", make it "./assets/"
  if (p.find('/') == std::string::npos && p != "." && p != "..") {
    p = "./" + p;
  }
  if (p.back() != '/')
    p += '/';
  return p;
}

int main(int argc, char **argv) {
  signal(SIGSEGV, crash_handler);
  signal(SIGABRT, crash_handler);

  // Parse CLI arg for asset root (first positional argument).
  // Usage:  ./love_rmlui [<asset-root>]
  // Default: "./"
  g_asset_root = normalise_path(argc > 1 ? argv[1] : nullptr);

  std::cout << "Starting LÖVE + RmlUi Integration (asset root: " << g_asset_root
            << ")..." << std::endl;

  sdl_init();

  lua_State *L = luaL_newstate();
  luaL_openlibs(L);

  love_init(L);
  rmlui_init(L);
  hotreload_register_lua_functions(L);

  // Add asset root to Lua module path so require works without prefix.
  lua_getglobal(L, "package");
  lua_getfield(L, -1, "path");
  size_t plen;
  const char *cur = lua_tolstring(L, -1, &plen);
  std::string lua_path(cur, plen);
  lua_path += ";" + g_asset_root + "?.lua;" + g_asset_root + "?/init.lua";
  lua_pop(L, 1);
  lua_pushstring(L, lua_path.c_str());
  lua_setfield(L, -2, "path");
  lua_pop(L, 1);

  std::string main_lua = g_asset_root + "main.lua";
  g_file_watcher.watch(main_lua);

  for (;;) {
    if (luaL_dofile(L, main_lua.c_str()) != LUA_OK) {
      std::cerr << "Error: " << lua_tostring(L, -1) << std::endl;
      lua_pop(L, 1);
    }

    // Standalone loop if love:run() wasn't called.
    lua_getglobal(L, "_love_running");
    if (!lua_toboolean(L, -1)) {
      lua_pop(L, 1);
      // Drain any stale SDL events left over from the LOVE event loop.
      SDL_Event dummy;
      while (SDL_PollEvent(&dummy)) {}
      std::cout << "Standalone RmlUi loop (no LOVE)." << std::endl;
      rmlui_standalone_loop();
    } else {
      lua_pop(L, 1);
    }

    std::cout << "Application exited." << std::endl;

    // Check restart or quit.
    lua_getglobal(L, "_love_restart");
    bool restart = lua_toboolean(L, -1);
    lua_pop(L, 1);
    restart = restart || g_hot_restart_pending;
    g_hot_restart_pending = false;

    {
      std::string changed;
      while (g_file_watcher.poll(changed)) {
        std::cout << "\xF0\x9F\x94\x84 " << changed << " (pending)\n";
        restart = true;
      }
    }

    if (!restart)
      break;

    // Hot restart — full Lua state reset (no window flicker)
    love_detach_window();

    // Full RmlUi teardown via PrepareForRestart().  This calls Rml::Shutdown()
    // internally to properly clean up the Lua plugin (g_L = nullptr), clear
    // all contexts, and reset the 'initialised' flag.  rmlui_init() below
    // will call RmlUi::Init() which runs Rml::Initialise() fresh.
    RmlUi::Get().PrepareForRestart();

    lua_close(L);

    L = luaL_newstate();
    luaL_openlibs(L);

    love_init(L);
    rmlui_init(L);
    hotreload_register_lua_functions(L);

    g_file_watcher.watch(main_lua);

    std::cout << "Restarting for hot reload..." << std::endl;
  }

  // Final app exit cleanup.  RmlUi::Shutdown() removes the current context
  // and calls Rml::Shutdown() (the engine is currently initialised from the
  // last restart cycle).  This happens before lua_close() so Lua event
  // listeners can still access the Lua state during cleanup.
  RmlUi::Get().Shutdown();
  lua_close(L);
  sdl_destroy_window();
  return 0;
}
