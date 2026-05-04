cmake_minimum_required(VERSION 3.19)
project(love-rmlui-demo CXX)

set(CMAKE_CXX_STANDARD 17)

# Paths to dependencies
set(RMLUI_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/deps/rmlui")
set(LOVE_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/deps/love")
set(LUA_ROOT "/Users/michal/.local/share/mise/installs/lua/5.1")

# Include directories
include_directories(
    "${RMLUI_ROOT}/Include"
    "${LOVE_ROOT}/src"
    "${LUA_ROOT}/include"
    "${RMLUI_ROOT}/Backends"
    "/opt/homebrew/include"
)

# Executable
add_executable(love_rmlui_demo 
    src/main.cpp 
    src/RmlUiBridge.cpp 
    src/LuaRmlUi.cpp 
    "${RMLUI_ROOT}/Backends/RmlUi_Renderer_GL3.cpp"
)

# Link libraries
target_link_libraries(love_rmlui_demo
    "${RMLUI_ROOT}/build/librmlui.dylib"
    "${LOVE_ROOT}/build/libliblove.dylib"
    "${LUA_ROOT}/lib/liblua.a"
    "/opt/homebrew/lib/libSDL3.dylib"
    "-framework OpenGL"
)

# Ensure dylibs are found at runtime
set_target_properties(love_rmlui_demo PROPERTIES 
    BUILD_WITH_INSTALL_RPATH TRUE
    INSTALL_RPATH "${CMAKE_CURRENT_SOURCE_DIR}/deps/rmlui/build;${CMAKE_CURRENT_SOURCE_DIR}/deps/love/build"
)