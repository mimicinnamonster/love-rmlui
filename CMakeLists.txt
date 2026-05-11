cmake_minimum_required(VERSION 3.25)
project(love-rmlui C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_CXX_STANDARD 17)

# Default to Debug if no build type is set (e.g. when configuring without -DCMAKE_BUILD_TYPE)
if(NOT CMAKE_BUILD_TYPE)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

message(STATUS "Build type: ${CMAKE_BUILD_TYPE}")
message(STATUS "Configuration: Debug symbols + ability to step into all libraries")

include(FetchContent)
include(ExternalProject)

# ============================================================================
# Build everything as shared/dynamic libraries so we can step into them in a
# debugger.  Only system libraries (SDL3, FreeType, OpenAL, OpenGL) remain
# external dynamic dependencies.
# ============================================================================
set(BUILD_SHARED_LIBS ON CACHE BOOL "Build shared libraries" FORCE)

# --- macOS / Homebrew paths ---
set(OPENAL_ROOT "/opt/homebrew/opt/openal-soft")
set(OPENAL_INCLUDE_DIR "${OPENAL_ROOT}/include/AL" CACHE PATH "Path to OpenAL include directory")
set(OPENAL_LIBRARY "${OPENAL_ROOT}/lib/libopenal.dylib" CACHE FILEPATH "Path to OpenAL library")

set(LOVE_JIT OFF CACHE BOOL "Use LuaJIT" FORCE)
set(RMLUI_LUA_BINDINGS ON CACHE BOOL "Build Lua bindings." FORCE)

# ============================================================================
# Lua 5.4 — shared library
# ============================================================================
FetchContent_Declare(
    lua_external
    URL https://www.lua.org/ftp/lua-5.4.7.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(lua_external)

set(LUA_SRC_DIR "${lua_external_SOURCE_DIR}/src")

# Collect Lua library sources, excluding the interpreter executables
file(GLOB LUA_ALL_SOURCES ${LUA_SRC_DIR}/*.c)
list(REMOVE_ITEM LUA_ALL_SOURCES
    "${LUA_SRC_DIR}/lua.c"
    "${LUA_SRC_DIR}/luac.c"
)

add_library(lua SHARED ${LUA_ALL_SOURCES})
target_include_directories(lua PUBLIC ${LUA_SRC_DIR})
target_compile_definitions(lua PRIVATE LUA_USE_MACOSX)
set_target_properties(lua PROPERTIES
    LIBRARY_OUTPUT_NAME "lua"
    INSTALL_NAME_DIR "@rpath"
)

# Path that LÖVE's ExternalProject will use to link against our Lua dylib
set(LUA_LIBRARY_PATH "${CMAKE_CURRENT_BINARY_DIR}/liblua.dylib")

# Cache variables so FindLua51 / love's CMake can find the right Lua
set(LUA_INCLUDE_DIR "${LUA_SRC_DIR}" CACHE PATH "Path to Lua include directory" FORCE)
set(LUA_LIBRARY lua CACHE STRING "Lua library target" FORCE)
set(LUA_LIBRARIES lua CACHE STRING "Lua libraries" FORCE)
set(Lua51_FOUND TRUE CACHE BOOL "" FORCE)
set(Lua51_INCLUDE_DIR "${LUA_SRC_DIR}" CACHE PATH "" FORCE)
set(Lua51_LIBRARIES lua CACHE STRING "" FORCE)

# ============================================================================
# RmlUi — shared library (controlled by BUILD_SHARED_LIBS=ON above)
# ============================================================================
FetchContent_Declare(rmlui GIT_REPOSITORY https://github.com/mikke89/RmlUi.git GIT_TAG master)
FetchContent_MakeAvailable(rmlui)

# ============================================================================
# LÖVE Engine — shared library (built externally because it has 30+ internal
# sub-targets that we don't want in our main build).
# ============================================================================
if(POLICY CMP0169)
    cmake_policy(SET CMP0169 OLD)
endif()
FetchContent_Declare(love GIT_REPOSITORY https://github.com/love2d/love.git GIT_TAG main)
FetchContent_GetProperties(love)
if(NOT love_POPULATED)
    FetchContent_Populate(love)
endif()

set(LOVE_BINARY_DIR "${CMAKE_BINARY_DIR}/love-external-build")
set(LOVE_LIB_PATH "${LOVE_BINARY_DIR}/liblove.dylib")

# LÖVE uses lua_cpcall (removed in Lua 5.2). Inject a compat shim via global
# CXX flags so every translation unit in LÖVE gets the static inline shim.
ExternalProject_Add(love_external
    SOURCE_DIR ${love_SOURCE_DIR}
    BINARY_DIR ${LOVE_BINARY_DIR}
    DOWNLOAD_COMMAND ""
    UPDATE_COMMAND ""
    INSTALL_COMMAND ""
    CMAKE_ARGS
        -DCMAKE_BUILD_TYPE=${CMAKE_BUILD_TYPE}
        -DCMAKE_C_COMPILER=${CMAKE_C_COMPILER}
        -DCMAKE_CXX_COMPILER=${CMAKE_CXX_COMPILER}
        "-DCMAKE_CXX_FLAGS:STRING=-I${LUA_SRC_DIR} -include ${CMAKE_CURRENT_SOURCE_DIR}/src/lua.h"
        -DLOVE_LIB_NAME=love
        -DLOVE_JIT=OFF
        -DOPENAL_ROOT=${OPENAL_ROOT}
        -DOPENAL_INCLUDE_DIR=${OPENAL_INCLUDE_DIR}
        -DOPENAL_LIBRARY=${OPENAL_LIBRARY}
        -DLUA_INCLUDE_DIR=${LUA_SRC_DIR}
        -DLUA_LIBRARY:STRING=${LUA_LIBRARY_PATH}
        -DLUA_LIBRARIES:STRING=${LUA_LIBRARY_PATH}
        -DLua51_FOUND:BOOL=TRUE
        -DLua51_INCLUDE_DIR=${LUA_SRC_DIR}
        -DLua51_LIBRARIES:STRING=${LUA_LIBRARY_PATH}
    BUILD_BYPRODUCTS ${LOVE_LIB_PATH}
    DEPENDS lua
)

# Import LÖVE's shared library
add_library(liblove SHARED IMPORTED GLOBAL)
set_target_properties(liblove PROPERTIES
    IMPORTED_LOCATION ${LOVE_LIB_PATH}
    INTERFACE_INCLUDE_DIRECTORIES
        "${love_SOURCE_DIR}/src;${love_SOURCE_DIR}/src/modules;${love_SOURCE_DIR}/src/libraries/glad"
)
add_dependencies(liblove love_external)

# ============================================================================
# Main executable — links against all shared libraries
# ============================================================================
add_executable(love_rmlui
    src/main.cpp
    src/lua.cpp
    src/love.cpp
    src/hotreload.cpp
    src/sdl.cpp
    src/rmlui.cpp
    "${rmlui_SOURCE_DIR}/Backends/RmlUi_Renderer_GL3.cpp"
)

target_include_directories(love_rmlui PRIVATE
    "${rmlui_SOURCE_DIR}/Include"
    "${rmlui_SOURCE_DIR}/Backends"
    "${love_SOURCE_DIR}/src"
    "${love_SOURCE_DIR}/src/modules"
    "${love_SOURCE_DIR}/src/libraries/glad"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${rmlui_SOURCE_DIR}/Source"
    "/opt/homebrew/include"
)

target_compile_definitions(love_rmlui PRIVATE
    RMLUI_NUM_MSAA_SAMPLES=0
)

find_package(SDL3 3.1.3 REQUIRED CONFIG)

target_link_libraries(love_rmlui
    rmlui          # RmlUi core (shared)
    rmlui_lua      # RmlUi Lua bindings (shared)
    rmlui_debugger # RmlUi debugger (shared)
    liblove        # LÖVE engine (shared)
    lua            # Lua (shared)
    SDL3::SDL3
    "-framework OpenGL"
)

# Let the dynamic linker find all our shared libraries at runtime
if(APPLE)
    target_link_options(love_rmlui PRIVATE
        "-Wl,-rpath,${LOVE_BINARY_DIR}"
        "-Wl,-rpath,${CMAKE_CURRENT_BINARY_DIR}"
        "-Wl,-rpath,${CMAKE_BINARY_DIR}/_deps/rmlui-build/Source/Core"
        "-Wl,-rpath,${CMAKE_BINARY_DIR}/_deps/rmlui-build/Source/Lua"
        "-Wl,-rpath,${CMAKE_BINARY_DIR}/_deps/rmlui-build/Source/Debugger"
        "-Wl,-rpath,/opt/homebrew/lib"
    )
endif()

# ============================================================================
# Asset handling
#
# Debug:   Symlink source assets into the build directory so that edits in
#          the source tree directly trigger the FileWatcher for hot reload.
# Release: Copy assets so the build directory is fully self-contained.
# ============================================================================
if(CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_custom_target(copy_assets ALL
        COMMAND ${CMAKE_COMMAND} -E rm -rf ${CMAKE_BINARY_DIR}/assets
        COMMAND ${CMAKE_COMMAND} -E create_symlink ${CMAKE_CURRENT_SOURCE_DIR}/assets ${CMAKE_BINARY_DIR}/assets
        COMMENT "Symlinking assets into build directory (Debug hot-reload)"
    )
else()
    add_custom_target(copy_assets ALL
        COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets ${CMAKE_BINARY_DIR}/assets
        COMMENT "Copying assets to build directory"
    )
endif()
add_dependencies(love_rmlui copy_assets)

# ============================================================================
# Debug symbols (dSYM) for the executable — only in Debug builds
# ============================================================================
if(APPLE AND CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_custom_command(TARGET love_rmlui POST_BUILD
        COMMAND dsymutil "$<TARGET_FILE:love_rmlui>" -o "$<TARGET_FILE:love_rmlui>.dSYM"
        COMMENT "Generating dSYM bundle for debug symbols"
    )
endif()
