cmake_minimum_required(VERSION 3.19)
project(love-rmlui C CXX)

set(CMAKE_C_STANDARD 99)
set(CMAKE_CXX_STANDARD 17)

# Ensure debug symbols and no optimization for all targets
add_compile_options(-O0 -g)
add_link_options("-g")
add_definitions(-DLUA_USE_MACOSX)

include(FetchContent)
include(ExternalProject)

# --- Configuration ---
set(OPENAL_ROOT "/opt/homebrew/opt/openal-soft")
set(OPENAL_INCLUDE_DIR "${OPENAL_ROOT}/include/AL" CACHE PATH "Path to OpenAL include directory")
set(OPENAL_LIBRARY "${OPENAL_ROOT}/lib/libopenal.dylib" CACHE FILEPATH "Path to OpenAL library")

set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build shared libraries" FORCE)
set(LOVE_STATIC_LIB ON CACHE BOOL "Build Love as static library" FORCE)
set(LOVE_LIB_NAME "liblove.a" CACHE STRING "The name of the lua library" FORCE)

# --- Lua 5.1 Source Build ---
FetchContent_Declare(
    lua_external
    URL https://www.lua.org/ftp/lua-5.1.5.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(lua_external)

# Set Lua variables for find_package(Lua51) and LÖVE's build
set(LUA_INCLUDE_DIR "${lua_external_SOURCE_DIR}/src" CACHE PATH "Path to Lua include directory" FORCE)
set(LUA_LIBRARY lua_external_lib CACHE FILEPATH "Path to Lua library" FORCE)
set(LUA_LIBRARIES lua_external_lib CACHE STRING "Lua libraries" FORCE)
set(Lua51_FOUND TRUE CACHE BOOL "" FORCE)
set(Lua51_INCLUDE_DIR "${lua_external_SOURCE_DIR}/src" CACHE PATH "" FORCE)
set(Lua51_LIBRARIES lua_external_lib CACHE STRING "" FORCE)

# Build Lua using the native Makefile, overriding CFLAGS to ensure debug symbols
add_custom_target(
    build_lua_liblua
    COMMAND sh -c "make -C ${lua_external_SOURCE_DIR}/src CFLAGS='-O0 -g -Wall -fPIC -DLUA_USE_MACOSX' MYCFLAGS='-O0 -g -Wall -fPIC -DLUA_USE_MACOSX' liblua.a"
    COMMENT "Building Lua 5.1 with debug symbols"
    VERBATIM
)

add_library(lua_external_lib STATIC IMPORTED)
set_target_properties(lua_external_lib PROPERTIES
    IMPORTED_LOCATION ${lua_external_SOURCE_DIR}/src/liblua.a
    INTERFACE_INCLUDE_DIRECTORIES ${lua_external_SOURCE_DIR}/src
)
add_dependencies(lua_external_lib build_lua_liblua)

# Ensure LÖVE uses Lua 5.1 and NOT LuaJIT
set(LOVE_JIT OFF CACHE BOOL "Use LuaJIT" FORCE)

# Override Love2D's Lua search to use our source-built version
set(LUA_INCLUDE_DIR "${lua_external_SOURCE_DIR}/src" CACHE PATH "Path to Lua include directory" FORCE)
set(LUA_LIBRARY lua_external_lib CACHE FILEPATH "Path to Lua library" FORCE)
set(LUA_LIBRARIES lua_external_lib CACHE STRING "Lua libraries" FORCE)

# --- Other Dependencies ---
FetchContent_Declare(rmlui GIT_REPOSITORY https://github.com/mikke89/RmlUi.git GIT_TAG master)
FetchContent_Declare(love GIT_REPOSITORY https://github.com/love2d/love.git GIT_TAG main)
FetchContent_MakeAvailable(rmlui love)

# --- Main Target ---
add_executable(love_rmlui 
    src/main.cpp 
    src/love.cpp 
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

# Tell RmlUi's GL3 backend to use LOVE's already-loaded GL function pointers
# instead of loading its own glad2 via dlopen (which can conflict with SDL_GL_GetProcAddress)
target_compile_definitions(love_rmlui PRIVATE
    RMLUI_GL3_CUSTOM_LOADER="rmlui_gl3_loader.h"
    RMLUI_NUM_MSAA_SAMPLES=0
)

# Force load Lua symbols to prevent them from being stripped by liblove's visibility settings
if(APPLE)
    # target_link_options(love_rmlui PRIVATE "-Wl,-force_load,${lua_external_SOURCE_DIR}/src/liblua.a")
endif()

target_link_libraries(love_rmlui rmlui liblove "-framework OpenGL")

# --- Asset Copying (tracked as a proper dependency so changes trigger copy) ---
file(GLOB_RECURSE ASSET_FILES ${CMAKE_CURRENT_SOURCE_DIR}/assets/*)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/assets)
add_custom_command(
    OUTPUT ${CMAKE_BINARY_DIR}/assets-stamp
    DEPENDS ${ASSET_FILES}
    COMMAND ${CMAKE_COMMAND} -E copy_directory ${CMAKE_CURRENT_SOURCE_DIR}/assets ${CMAKE_BINARY_DIR}/assets
    COMMAND ${CMAKE_COMMAND} -E touch ${CMAKE_BINARY_DIR}/assets-stamp
    COMMENT "Copying assets to build directory"
)
add_custom_target(copy_assets DEPENDS ${CMAKE_BINARY_DIR}/assets-stamp)
add_dependencies(love_rmlui copy_assets)

if(APPLE AND CMAKE_BUILD_TYPE STREQUAL "Debug")
    add_custom_command(TARGET love_rmlui POST_BUILD
        COMMAND dsymutil "$<TARGET_FILE:love_rmlui>" -o "$<TARGET_FILE:love_rmlui>.dSYM"
        COMMENT "Generating dSYM bundle for debug symbols"
    )
endif()
