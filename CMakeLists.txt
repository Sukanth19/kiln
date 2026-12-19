cmake_minimum_required(VERSION 3.20)
project(kiln LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(NOT CMAKE_BUILD_TYPE)
  set(CMAKE_BUILD_TYPE RelWithDebInfo)
endif()
option(KILN_SANITIZE "Build with address and undefined behaviour sanitizers" OFF)

find_package(SDL3 REQUIRED)
add_compile_options(-Wall -Wextra -Wshadow)
if(KILN_SANITIZE)
  add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=undefined)
  add_link_options(-fsanitize=address,undefined)
endif()

# No window or gpu needed: ecs, physics, scene files, mesh data.
add_library(kiln_core engine/physics.cpp engine/scene_file.cpp engine/mesh_data.cpp)
target_include_directories(kiln_core PUBLIC engine)

# Window, input, opengl.
add_library(kiln engine/app.cpp engine/input.cpp engine/assets.cpp engine/renderer_gl.cpp)
target_link_libraries(kiln PUBLIC kiln_core SDL3::SDL3)

# Game rules, also headless so the tests can play the levels.
add_library(marble_rules game/world.cpp game/bot.cpp)
target_include_directories(marble_rules PUBLIC game)
target_link_libraries(marble_rules PUBLIC kiln_core)

add_executable(marble game/main.cpp game/play_scene.cpp)
target_link_libraries(marble PRIVATE kiln marble_rules)
target_compile_definitions(marble PRIVATE KILN_ASSET_DIR="${CMAKE_SOURCE_DIR}/assets")

enable_testing()
add_executable(kiln_tests tests/tests.cpp)
target_link_libraries(kiln_tests PRIVATE kiln marble_rules)
target_compile_definitions(kiln_tests PRIVATE KILN_ASSET_DIR="${CMAKE_SOURCE_DIR}/assets")
add_test(NAME kiln_tests COMMAND kiln_tests)
