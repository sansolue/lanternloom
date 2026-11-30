cmake_minimum_required(VERSION 3.16)
project(lanternloom C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Export runtimes (see tools/build-runtimes.sh) build only the engine, against a static
# raylib compiled from source, so the exported game runs without Homebrew/DLLs.
option(LANTERNLOOM_RUNTIME_ONLY "Build only the engine (an export runtime)" OFF)
# Release builds of the editor (tools/dist.sh): static raylib, no paths from the build machine.
option(LANTERNLOOM_DIST "Build the editor + engine for a release package" OFF)
if (LANTERNLOOM_RUNTIME_ONLY OR LANTERNLOOM_DIST)
    set(_fetch_default ON)
else()
    set(_fetch_default OFF)
endif()
option(LANTERNLOOM_FETCH_RAYLIB "Build raylib from source as a static library" ${_fetch_default})

if (NOT LANTERNLOOM_FETCH_RAYLIB)
    # Prefer a system raylib (e.g. Homebrew)
    find_package(raylib QUIET)
    if (NOT raylib_FOUND)
        find_package(PkgConfig QUIET)
        if (PkgConfig_FOUND)
            pkg_check_modules(RAYLIB IMPORTED_TARGET raylib)
        endif()
        if (RAYLIB_FOUND)
            add_library(raylib INTERFACE IMPORTED)
            target_link_libraries(raylib INTERFACE PkgConfig::RAYLIB)
        endif()
    endif()
endif()
if (NOT TARGET raylib)
    include(FetchContent)
    FetchContent_Declare(raylib
        GIT_REPOSITORY https://github.com/raysan5/raylib.git
        GIT_TAG 6.0
        GIT_SHALLOW TRUE)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(CUSTOMIZE_BUILD OFF CACHE BOOL "" FORCE)
    set(GLFW_BUILD_WAYLAND OFF CACHE BOOL "" FORCE)   # X11 only: runs everywhere via XWayland
    FetchContent_MakeAvailable(raylib)
endif()

if (LANTERNLOOM_RUNTIME_ONLY)
    set(SAMPLE_PROJECT "game")   # don't bake a path from the build machine into shipped games
elseif (LANTERNLOOM_DIST)
    set(SAMPLE_PROJECT "sample") # the release ships the sample next to the editor
else()
    set(SAMPLE_PROJECT "${CMAKE_SOURCE_DIR}/assets")
endif()

# core/   shared by the engine and the editor: file formats, tilesets, scripts, assets.
#         It must not depend on engine/ or editor/.
file(GLOB CORE_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/core/*.c)
add_library(lanternloom_core STATIC ${CORE_SOURCES})
target_include_directories(lanternloom_core PUBLIC ${CMAKE_SOURCE_DIR}/core)
target_link_libraries(lanternloom_core PUBLIC raylib m)
target_compile_definitions(lanternloom_core PUBLIC ASSETS_PATH="${SAMPLE_PROJECT}")

# engine/  the game runtime (the player)
file(GLOB ENGINE_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/engine/*.c)
add_executable(lanternloom ${ENGINE_SOURCES})
target_include_directories(lanternloom PRIVATE ${CMAKE_SOURCE_DIR}/engine)
target_link_libraries(lanternloom PRIVATE lanternloom_core)
if (WIN32)
    set_target_properties(lanternloom PROPERTIES WIN32_EXECUTABLE ON)  # no console window
    if (MINGW)
        target_link_options(lanternloom PRIVATE -static)              # no libgcc/winpthread DLLs
    endif()
endif()

# The editor
file(GLOB EDITOR_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/editor/*.c)
if (EDITOR_SOURCES AND NOT LANTERNLOOM_RUNTIME_ONLY)
    add_executable(lanternloom-editor ${EDITOR_SOURCES})
    target_include_directories(lanternloom-editor PRIVATE ${CMAKE_SOURCE_DIR}/editor)
    target_link_libraries(lanternloom-editor PRIVATE lanternloom_core)
    add_dependencies(lanternloom-editor lanternloom) # playtest launches the engine
    if (WIN32)
        if (MINGW)
            target_link_options(lanternloom-editor PRIVATE -static)
        endif()
        if (LANTERNLOOM_DIST)
            # no console window; --export still works from scripts (exit status), just silently
            set_target_properties(lanternloom-editor PROPERTIES WIN32_EXECUTABLE ON)
        endif()
    endif()
endif()

# Bakes placeholder tileset/sprite PNGs into assets/ (run: ./build/assetgen)
set(ALL_TARGETS lanternloom_core lanternloom)
if (NOT LANTERNLOOM_RUNTIME_ONLY)
    add_executable(assetgen ${CMAKE_SOURCE_DIR}/tools/assetgen.c ${CMAKE_SOURCE_DIR}/tools/tilegen.c)
    target_link_libraries(assetgen PRIVATE raylib m)
    target_compile_definitions(assetgen PRIVATE ASSETS_PATH="${SAMPLE_PROJECT}")
    list(APPEND ALL_TARGETS assetgen)
endif()
if (TARGET lanternloom-editor)
    list(APPEND ALL_TARGETS lanternloom-editor)
endif()
foreach(t ${ALL_TARGETS})
    if (CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(${t} PRIVATE -Wall -Wextra -Wno-unused-parameter)
    endif()
    if (CMAKE_C_COMPILER_ID STREQUAL "GNU")
        # paths are built in fixed buffers on purpose; GCC flags every snprintf that could cut one short
        target_compile_options(${t} PRIVATE -Wno-format-truncation)
    endif()
    if (APPLE AND NOT t STREQUAL "lanternloom_core")
        target_link_libraries(${t} PRIVATE "-framework IOKit" "-framework Cocoa" "-framework OpenGL")
    endif()
endforeach()
