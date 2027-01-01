# imaginatorsrecomp - ReXGlue Recompiled Project
#
# SDK boilerplate lives in generated/rexglue.cmake.

cmake_minimum_required(VERSION 3.25)
project(imaginatorsrecomp LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# Build the SDK from the pinned submodule when present; otherwise generated/rexglue.cmake falls back
# to an installed SDK found through find_package. Pass -DREXSDK_DIR=<path> to use another checkout.
if(NOT REXSDK_DIR AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/rexglue-sdk/CMakeLists.txt")
    set(REXSDK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/rexglue-sdk" CACHE PATH
        "Path to the rexglue-sdk source tree" FORCE)
endif()

# Vulkan next to D3D12 (the SDK leaves it off on Windows): gpu_backend = "vulkan" picks it; D3D12
# stays the default (as in SwapForceRecomp, where both ran about equally fast).
set(REXGLUE_USE_VULKAN ON CACHE BOOL "Enable Vulkan graphics backend")
# The SDK's native Vulkan renderer (rexgpu-native.dll, by mitch030504, SDK PR #4) next to the Xenos one, picked with
# gpu_backend = "native" (F4 > Graphics > DirectX or Vulkan). A normal variable, not the cache: the SDK's
# option() keeps it (CMP0077), so an older build folder's cached OFF doesn't win.
set(REXGLUE_BUILD_NATIVE_GPU ON)

# Builds keep no path of the machine they were made on: the source folder is mapped away in
# __FILE__ (the logs' source locations) and the debug info, for every target here and in the SDK and
# the library. The setups on GitHub Releases are passed on (checked: no user folder left in the exe
# and its DLLs).
add_compile_options("$<$<COMPILE_LANGUAGE:C,CXX>:-ffile-prefix-map=${CMAKE_SOURCE_DIR}/=>")

# Profile-guided optimization, off unless asked for (thirdparty/skylanders-portal/cmake/pgo.cmake:
# SKYLANDERS_PGO=generate for training runs, SKYLANDERS_PGO_PROFILE=<profile> for the optimized
# build); before the SDK, so its targets get it too.
include(thirdparty/skylanders-portal/cmake/pgo.cmake)

include(generated/rexglue.cmake)

# Portal of Power support (thirdparty/skylanders-portal, shared with other Skylanders recomps).
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/thirdparty/skylanders-portal/CMakeLists.txt")
    message(FATAL_ERROR "thirdparty/skylanders-portal is missing. Run: git submodule update --init --recursive")
endif()
add_subdirectory(thirdparty/skylanders-portal)

# Recompiled code is generated from the user's own default.xex and is not in the repository.
if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/generated/default/sources.cmake")
    message(WARNING
        "No recompiled code yet (generated/default/sources.cmake is missing).\n"
        "  1. Put your extracted game disc in rom/ (rom/default.xex must exist).\n"
        "  2. Run:  cmake --build --preset <preset> --target imaginatorsrecomp_codegen\n"
        "  3. Re-run:  cmake --preset <preset>\n"
        "  4. Build:  cmake --build --preset <preset>\n"
        "See README.md.")
endif()

# Sources
set(IMAGINATORSRECOMP_SOURCES
    src/main.cpp
    src/game/kernel_stubs.cpp
    src/game/magic_moment_watch.cpp
    src/game/game_fonts.cpp
    src/game/controller_picture.cpp
    src/game/figure_check.cpp
    src/game/game_data.cpp
    src/game/hats.cpp
    src/game/level_names.cpp
    src/game/toy_images.cpp
    src/game/toy_upgrades.cpp
    src/hooks/camera_keep_hook.cpp
    src/hooks/difficulty_hook.cpp
    src/hooks/duck_gallery_hook.cpp
    src/hooks/figure_intro_hook.cpp
    src/hooks/frame_rate_hook.cpp
    src/hooks/fxaa_scale_hook.cpp
    src/hooks/gem_mark_hook.cpp
    src/hooks/game_heap_hook.cpp
    src/hooks/intro_skip_hook.cpp
    src/hooks/god_mode_hook.cpp
    src/hooks/gong_cheat_hook.cpp
    src/hooks/attribute_cheats_hook.cpp
    src/hooks/portrait_readback_hook.cpp
    src/hooks/relative_camera_guard_hook.cpp
    src/hooks/photo_marks_hook.cpp
    src/hooks/photo_mode_hook.cpp
    src/hooks/photo_walls_hook.cpp
    src/hooks/post_effects_hook.cpp
    src/hooks/save_before_swap_hook.cpp
    src/hooks/scene_size_hook.cpp
    src/hooks/seller_hook.cpp
    src/hooks/shop_dialog_hook.cpp
    src/hooks/skip_talks_hook.cpp
    src/hooks/stuck_falling_hook.cpp
    src/hooks/physics_rest_hook.cpp
    src/hooks/tick_rest_hook.cpp
    src/hooks/toy_year_damage_hook.cpp
    src/hooks/ultrawide_hook.cpp
    src/hooks/free_camera_hook.cpp
    src/hooks/where_hook.cpp
    src/hooks/keep_heroics_hook.cpp
    src/hooks/level_script_time_hook.cpp
    src/hooks/player_place_hook.cpp
    src/localization.cpp
    src/settings_pages.cpp
)

if(WIN32)
    add_executable(imaginatorsrecompiled WIN32 ${IMAGINATORSRECOMP_SOURCES})
else()
    add_executable(imaginatorsrecompiled ${IMAGINATORSRECOMP_SOURCES})
endif()

rexglue_setup_target(imaginatorsrecompiled GPU_PLUGINS xenos native)

# The developer kit (a separate private repository, tsapZ/SkylandersDevKit): level loading and
# level sweeps for test runs. Built only into a developer build folder (a local
# CMakeUserPresets.json preset), never into a release. Off unless SKYLANDERS_DEVKIT_DIR points at
# a checkout of it.
set(SKYLANDERS_DEVKIT_DIR "" CACHE PATH "A checkout of SkylandersDevKit to build in (empty: none)")
if(SKYLANDERS_DEVKIT_DIR)
    include("${SKYLANDERS_DEVKIT_DIR}/games/im/devkit.cmake")
    skylanders_devkit_add(imaginatorsrecompiled)
endif()

if(REXSDK_DIR)
    # An installed SDK ships imgui's headers next to its own; an in-tree build must point at them.
    target_include_directories(imaginatorsrecompiled PRIVATE "${REXSDK_DIR}/thirdparty/imgui")
endif()

# Seed a fresh build dir with the settings-file template. Never overwrites an existing one: the
# in-game F4 Settings overlay saves the user's own changes to this exact file.
if(NOT EXISTS "${CMAKE_BINARY_DIR}/imaginatorsrecomp.toml")
    file(COPY_FILE "${CMAKE_CURRENT_SOURCE_DIR}/imaginatorsrecomp.toml.example" "${CMAKE_BINARY_DIR}/imaginatorsrecomp.toml")
endif()

target_link_libraries(imaginatorsrecompiled PRIVATE skylanders_portal_rex skylanders_alchemy)
# The exe's icon: the game's logo from the owner's disc (rom/nxeart), made at build time (#6).
skylanders_game_icon(imaginatorsrecompiled "${CMAKE_CURRENT_SOURCE_DIR}/rom")

# --- Pinned game executable -------------------------------------------------
# The disc check (skylanders-portal src/xex, cmake/game_xex.cmake): the supported discs' SHA-256
# from docs/game/default.xex.sha256 in the game and in imaginatorsrecomp_xexcheck, the installer's check,
# with their tests.
# The title update 1.1.0 (Imaginators #19: its two new levels) has its own exe,
# imaginatorsrecompiled_update, built from the US disc (the only one it patches; its code is the European
# disc's) and the update's default.xexp (README, The title update). The game starts it when update\ beside rom\
# holds that update and the disc is the US one (skylanders-portal src/xex/title_update.h).
skylanders_game_xex(TARGET imaginatorsrecompiled PREFIX imaginatorsrecomp TITLE "Skylanders: Imaginators"
                    HASH_FILE "${CMAKE_CURRENT_SOURCE_DIR}/docs/game/default.xex.sha256"
                    UPDATES "imaginatorsrecompiled_update@591d84c9da765c22ca6d4aef554324b8c01ca184c343b6b31c1d240b6506842b@059ed17ca0a457f05deb3d5ccde742528dc92dcb678844cab1e7415d7786e34b")
