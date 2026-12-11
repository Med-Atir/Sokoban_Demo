cmake_minimum_required(VERSION 3.24)
project(Sokoban LANGUAGES C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
add_subdirectory(externals/SDL)
if(UNIX AND NOT APPLE)
    if(NOT SDL_PIPEWIRE AND NOT SDL_PULSEAUDIO AND NOT SDL_ALSA)
        message(WARNING
                "\n[Sokoban] No Linux audio backend found! Sound will be muted.\n"
                "Install headers first:\n"
                "  - Fedora:        sudo dnf install pipewire-devel\n"
                "  - Ubuntu/Debian/mint: sudo apt install libpipewire-0.3-dev\n"
        )
    endif()
    if(SDL_WAYLAND AND NOT SDL_WAYLAND_LIBDECOR)
        message(WARNING
                "\n[Sokoban] libdecor-0 not found! Window title bars may be missing on GNOME/Wayland.\n"
                "Install headers first:\n"
                "  - Fedora:        sudo dnf install libdecor-devel\n"
                "  - Ubuntu/Debian/Mint: sudo apt update && sudo apt install libpipewire-0.3-dev libdecor-0-dev\n"
        )
    endif()
endif()

find_package(Threads REQUIRED)
add_library(sqlite3 STATIC externals/SqLite/sqlite3.c)
target_include_directories(sqlite3 PUBLIC externals/SqLite)
target_link_libraries(sqlite3 PUBLIC Threads::Threads ${CMAKE_DL_LIBS})

add_library(sokoban_core STATIC
        core/grid.c
        core/rules.c
        core/stack.c
        core/bfs.c
        core/game.c
)
target_include_directories(sokoban_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_library(sokoban_storage STATIC
        storage/storage.c
)
target_include_directories(sokoban_storage PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(sokoban_storage PUBLIC sokoban_core sqlite3)

# <stdatomic.h> (used by the background solver) needs this switch on MSVC.
if(MSVC)
    target_compile_options(sokoban_core PUBLIC /experimental:c11atomics)
    target_compile_definitions(sokoban_core PUBLIC _CRT_SECURE_NO_WARNINGS)
endif()

if(MSVC)
    target_compile_options(sokoban_core PRIVATE /W4)
    target_compile_options(sokoban_storage PRIVATE /W4)
else()
    target_compile_options(sokoban_core PRIVATE -Wall -Wextra -Wpedantic)
    target_compile_options(sokoban_storage PRIVATE -Wall -Wextra -Wpedantic)
endif()

add_executable(Sokoban
        main.c
        ui/assets.c
        ui/characters.c
        ui/ui_solver.c
        ui/ui_board.c
        ui/ui_hud.c
        ui/ui_menus.c
        ui/ui_editor.c
        ui/ui_audio.c
)

target_include_directories(Sokoban PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}
)

if(MSVC)
    target_compile_options(Sokoban PRIVATE /W4)
else()
    target_compile_options(Sokoban PRIVATE -Wall -Wextra -Wpedantic)
endif()

target_link_libraries(Sokoban PRIVATE
        sokoban_core
        sokoban_storage
        sokoban_core
        SDL3::SDL3
)

if(UNIX)
    target_link_libraries(Sokoban PRIVATE m)
endif()

if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/tests/test_core.c")
    add_executable(sokoban_tests tests/test_core.c)
    target_include_directories(sokoban_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_compile_definitions(sokoban_tests PRIVATE
            SOKOBAN_TEST_TMP="${CMAKE_CURRENT_BINARY_DIR}/test_tmp")
    if(MSVC)
        target_compile_options(sokoban_tests PRIVATE /W4)
    else()
        target_compile_options(sokoban_tests PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    target_link_libraries(sokoban_tests PRIVATE sokoban_core sokoban_storage sokoban_core)
    if(UNIX)
        target_link_libraries(sokoban_tests PRIVATE m)
    endif()
endif()
