cmake_minimum_required(VERSION 3.19)
project(love-rmlui CXX)

set(CMAKE_CXX_STANDARD 17)

include(FetchContent)

# --- Configuration ---
set(LUA_ROOT "/Users/michal/.local/share/mise/installs/lua/5.1")
set(OPENAL_ROOT "/opt/homebrew/opt/openal-soft")

# Set these as CACHE variables so that dependencies can see them
set(LUA_INCLUDE_DIR "${LUA_ROOT}/include" CACHE PATH "Path to Lua include directory")
set(LUA_LIBRARY "${LUA_ROOT}/lib/liblua.a" CACHE FILEPATH "Path to Lua library")
set(LUA_LIBRARIES "${LUA_ROOT}/lib/liblua.a" CACHE STRING "Lua libraries")
set(OPENAL_INCLUDE_DIR "${OPENAL_ROOT}/include/AL" CACHE PATH "Path to OpenAL include directory")
set(OPENAL_LIBRARY "${OPENAL_ROOT}/lib/libopenal.dylib" CACHE FILEPATH "Path to OpenAL library")

# Build RmlUi as a static library
set(BUILD_SHARED_LIBS OFF CACHE BOOL "Build shared libraries" FORCE)

# --- Dependencies ---

# RmlUi
FetchContent_Declare(
    rmlui
    GIT_REPOSITORY https://github.com/mikke89/RmlUi.git
    GIT_TAG master
)

# Love2D
FetchContent_Declare(
    love
    GIT_REPOSITORY https://github.com/love2d/love.git
    GIT_TAG main
)

# Download and populate
FetchContent_MakeAvailable(rmlui love)

# --- Main Target ---

# The executable
add_executable(love_rmlui 
    src/main.cpp 
    src/love.cpp 
    src/rmlui.cpp 
    "${rmlui_SOURCE_DIR}/Backends/RmlUi_Renderer_GL3.cpp"
)

# Include directories
target_include_directories(love_rmlui PRIVATE 
    "${rmlui_SOURCE_DIR}/Include"
    "${rmlui_SOURCE_DIR}/Backends"
    "${love_SOURCE_DIR}/src"
    "${love_SOURCE_DIR}/src/libraries/glad"
    "${LUA_ROOT}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/src"
    "${rmlui_SOURCE_DIR}/Source"
    "/opt/homebrew/include"
)

# Link libraries
target_link_libraries(love_rmlui
    rmlui
    liblove
    "-framework OpenGL"
)
