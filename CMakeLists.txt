cmake_minimum_required(VERSION 3.20)
project(kiln LANGUAGES C CXX)
if(POLICY CMP0135)
  cmake_policy(SET CMP0135 NEW)
endif()
include(FetchContent)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
option(KILN_SANITIZE "Build with address and undefined behaviour sanitizers" OFF)

if(EMSCRIPTEN)
  # Lua errors and ours are exceptions, everything has to agree on how they work.
  add_compile_options(-fwasm-exceptions)
  add_link_options(-fwasm-exceptions)
  set(SDL_TESTS OFF)
  set(SDL_STATIC ON)
  set(SDL_SHARED OFF)
  FetchContent_Declare(SDL3
    URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.14/SDL3-3.4.14.tar.gz
    URL_HASH SHA256=30d4aa2b3037718142b32dffd4e72f917ebb6cc5227150e7bb9c45efb2153aeb EXCLUDE_FROM_ALL)
  FetchContent_MakeAvailable(SDL3)
else()
  find_package(SDL3 REQUIRED)
endif()
if(KILN_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=undefined)
  add_link_options(-fsanitize=address,undefined)
endif()

# Panels and widgets of the editor, v1.93.1-docking. The games do not use it.
FetchContent_Declare(imgui
  URL https://github.com/ocornut/imgui/archive/144727fad6ded3055d388dadc4072c9c25ee1891.tar.gz)
FetchContent_MakeAvailable(imgui)
add_library(imgui STATIC
  ${imgui_SOURCE_DIR}/imgui.cpp ${imgui_SOURCE_DIR}/imgui_draw.cpp ${imgui_SOURCE_DIR}/imgui_tables.cpp
  ${imgui_SOURCE_DIR}/imgui_widgets.cpp ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp
  ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui SYSTEM PUBLIC
  ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends ${imgui_SOURCE_DIR}/misc/cpp)
target_link_libraries(imgui PUBLIC SDL3::SDL3 ${CMAKE_DL_LIBS})
if(EMSCRIPTEN)
  target_compile_definitions(imgui PUBLIC IMGUI_IMPL_OPENGL_ES3)
endif()

# Compiled as c++, so lua errors are exceptions and run destructors.
FetchContent_Declare(lua
  URL https://www.lua.org/ftp/lua-5.4.8.tar.gz
  URL_HASH SHA256=4f18ddae154e793e46eeab727c59ef1c0c0c2b744e7b94219710d76f530629ae)
FetchContent_MakeAvailable(lua)
file(GLOB lua_sources ${lua_SOURCE_DIR}/src/*.c)
list(REMOVE_ITEM lua_sources ${lua_SOURCE_DIR}/src/lua.c ${lua_SOURCE_DIR}/src/luac.c)
set_source_files_properties(${lua_sources} PROPERTIES LANGUAGE CXX)
add_library(lua STATIC ${lua_sources})
target_include_directories(lua SYSTEM PUBLIC ${lua_SOURCE_DIR}/src)

add_compile_options(-Wall -Wextra -Wshadow)

# No window or gpu needed: ecs, physics, levels, files.
add_library(kiln_core engine/physics.cpp engine/scene_file.cpp engine/prefab.cpp engine/mesh_data.cpp engine/level.cpp
  engine/project.cpp engine/script.cpp engine/mixer.cpp engine/particles.cpp)
target_include_directories(kiln_core PUBLIC engine)
target_link_libraries(kiln_core PRIVATE lua)

# Window, input, opengl, running a game.
add_library(kiln_engine engine/app.cpp engine/input.cpp engine/assets.cpp engine/renderer_gl.cpp engine/stage.cpp
  engine/audio.cpp)
target_link_libraries(kiln_engine PUBLIC kiln_core SDL3::SDL3)

# The rules of the marble game, headless so the tests can play its levels.
add_library(marble_rules games/marble/world.cpp games/marble/bot.cpp)
target_include_directories(marble_rules PUBLIC games/marble)
target_link_libraries(marble_rules PUBLIC kiln_core)

# Every game a project can use.
add_library(kiln_games games/game_type.cpp games/marble/play_scene.cpp games/sandbox/sandbox_scene.cpp
  games/script/script_scene.cpp)
target_include_directories(kiln_games PUBLIC games)
target_link_libraries(kiln_games PUBLIC kiln_engine marble_rules)

# The editor, which can also run a project on its own.
add_executable(kiln editor/main.cpp editor/editor.cpp editor/panels.cpp editor/viewport.cpp editor/document.cpp
  editor/player.cpp editor/pictures.cpp)
target_link_libraries(kiln PRIVATE kiln_games imgui)
if(EMSCRIPTEN)
  # The page gets its own small file system with everything in it.
  target_compile_definitions(kiln PRIVATE KILN_SHADER_DIR="/shaders" KILN_PROJECTS_DIR="/projects"
    KILN_FONT="/fonts/Roboto-Medium.ttf" KILN_CODE_FONT="/fonts/Cousine-Regular.ttf")
  target_link_options(kiln PRIVATE
    -sMIN_WEBGL_VERSION=2 -sMAX_WEBGL_VERSION=2 -sALLOW_MEMORY_GROWTH -sSTACK_SIZE=1MB -sENVIRONMENT=web
    --shell-file ${CMAKE_SOURCE_DIR}/web/shell.html
    "SHELL:--preload-file ${CMAKE_SOURCE_DIR}/assets/shaders@/shaders"
    "SHELL:--preload-file ${CMAKE_SOURCE_DIR}/projects@/projects"
    "SHELL:--preload-file ${imgui_SOURCE_DIR}/misc/fonts/Roboto-Medium.ttf@/fonts/Roboto-Medium.ttf"
    "SHELL:--preload-file ${imgui_SOURCE_DIR}/misc/fonts/Cousine-Regular.ttf@/fonts/Cousine-Regular.ttf")
  file(GLOB_RECURSE web_files CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/assets/* ${CMAKE_SOURCE_DIR}/projects/*)
  set_target_properties(kiln PROPERTIES SUFFIX ".html" OUTPUT_NAME index RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/site
    LINK_DEPENDS "${web_files};${CMAKE_SOURCE_DIR}/web/shell.html")
  return()  # the tests run on the desktop
endif()
target_compile_definitions(kiln PRIVATE
  KILN_SHADER_DIR="${CMAKE_SOURCE_DIR}/assets/shaders"
  KILN_PROJECTS_DIR="${CMAKE_SOURCE_DIR}/projects"
  KILN_FONT="${imgui_SOURCE_DIR}/misc/fonts/Roboto-Medium.ttf"
  KILN_CODE_FONT="${imgui_SOURCE_DIR}/misc/fonts/Cousine-Regular.ttf")

enable_testing()
add_executable(kiln_tests tests/tests.cpp editor/document.cpp)
target_include_directories(kiln_tests PRIVATE editor)
target_link_libraries(kiln_tests PRIVATE kiln_games)
target_compile_definitions(kiln_tests PRIVATE KILN_PROJECTS_DIR="${CMAKE_SOURCE_DIR}/projects")
add_test(NAME kiln_tests COMMAND kiln_tests)
