cmake_minimum_required(VERSION 3.16)
project(lanternloom C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# Prefer a system raylib (e.g. Homebrew); fall back to fetching it.
find_package(raylib QUIET)
if (NOT raylib_FOUND)
    find_package(PkgConfig QUIET)
    if (PkgConfig_FOUND)
        pkg_check_modules(RAYLIB IMPORTED_TARGET raylib)
    endif()
    if (RAYLIB_FOUND)
        add_library(raylib INTERFACE IMPORTED)
        target_link_libraries(raylib INTERFACE PkgConfig::RAYLIB)
    else()
        include(FetchContent)
        FetchContent_Declare(raylib
            GIT_REPOSITORY https://github.com/raysan5/raylib.git
            GIT_TAG 5.5
            GIT_SHALLOW TRUE)
        set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
        FetchContent_MakeAvailable(raylib)
    endif()
endif()

set(SAMPLE_PROJECT "${CMAKE_SOURCE_DIR}/assets")

# Code shared by the engine and the editor: file formats, tilesets, scripts, assets.
set(CORE_SOURCES
    src/core.c src/util.c src/actor.c src/state.c src/tileset.c
    src/assets.c src/scriptparse.c src/config.c src/status.c src/quests.c)
add_library(lanternloom_core STATIC ${CORE_SOURCES})
target_include_directories(lanternloom_core PUBLIC ${CMAKE_SOURCE_DIR}/include)
target_link_libraries(lanternloom_core PUBLIC raylib m)
target_compile_definitions(lanternloom_core PUBLIC ASSETS_PATH="${SAMPLE_PROJECT}")

# The game engine / player
file(GLOB ENGINE_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/src/*.c)
foreach(f ${CORE_SOURCES})
    list(REMOVE_ITEM ENGINE_SOURCES ${CMAKE_SOURCE_DIR}/${f})
endforeach()
add_executable(lanternloom ${ENGINE_SOURCES})
target_link_libraries(lanternloom PRIVATE lanternloom_core)

# The editor
file(GLOB EDITOR_SOURCES CONFIGURE_DEPENDS ${CMAKE_SOURCE_DIR}/editor/*.c)
if (EDITOR_SOURCES)
    add_executable(lanternloom-editor ${EDITOR_SOURCES})
    target_include_directories(lanternloom-editor PRIVATE ${CMAKE_SOURCE_DIR}/editor)
    target_link_libraries(lanternloom-editor PRIVATE lanternloom_core)
    add_dependencies(lanternloom-editor lanternloom) # playtest launches the engine
endif()

# Bakes placeholder tileset/sprite PNGs into assets/ (run: ./build/assetgen)
add_executable(assetgen ${CMAKE_SOURCE_DIR}/tools/assetgen.c)
target_link_libraries(assetgen PRIVATE raylib m)
target_compile_definitions(assetgen PRIVATE ASSETS_PATH="${SAMPLE_PROJECT}")

set(ALL_TARGETS lanternloom_core lanternloom assetgen)
if (TARGET lanternloom-editor)
    list(APPEND ALL_TARGETS lanternloom-editor)
endif()
foreach(t ${ALL_TARGETS})
    if (CMAKE_C_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(${t} PRIVATE -Wall -Wextra -Wno-unused-parameter)
    endif()
    if (APPLE AND NOT t STREQUAL "lanternloom_core")
        target_link_libraries(${t} PRIVATE "-framework IOKit" "-framework Cocoa" "-framework OpenGL")
    endif()
endforeach()
