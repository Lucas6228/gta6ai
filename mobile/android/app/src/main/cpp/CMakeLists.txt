cmake_minimum_required(VERSION 3.22)

project(gta6_android C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# This CMake project is used only by the Android Gradle build. It mirrors the
# desktop target but links raylib's Android/OpenGL ES backend and keeps the
# game single-player: libdatachannel is not built for Android in v1.4.0.
set(GTA6_ENABLE_NETWORK OFF CACHE BOOL "" FORCE)
set(PLATFORM Android CACHE STRING "" FORCE)
set(GRAPHICS GRAPHICS_API_OPENGL_ES2 CACHE STRING "" FORCE)

set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
set(CUSTOMIZE_BUILD OFF CACHE BOOL "" FORCE)
set(SUPPORT_MODULE_RSHAPES ON CACHE BOOL "" FORCE)
set(SUPPORT_MODULE_RTEXT ON CACHE BOOL "" FORCE)
set(SUPPORT_MODULE_RTEXTURES ON CACHE BOOL "" FORCE)
set(SUPPORT_MODULE_RMODELS ON CACHE BOOL "" FORCE)
set(SUPPORT_MODULE_RAUDIO ON CACHE BOOL "" FORCE)

set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "" FORCE)

# raylib's Android backend expects ANDROID_NDK; CMake also exposes it as
# CMAKE_ANDROID_NDK depending on the toolchain version.
if(NOT ANDROID_NDK AND CMAKE_ANDROID_NDK)
  set(ANDROID_NDK "${CMAKE_ANDROID_NDK}")
endif()

include(FetchContent)
FetchContent_Declare(
  raylib
  URL https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(raylib)

# From mobile/android/app/src/main/cpp back to the repository root.
set(GTA6_ROOT "${CMAKE_CURRENT_LIST_DIR}/../../../../../..")

add_library(gta6_core STATIC
  ${GTA6_ROOT}/src/game/math.cpp
  ${GTA6_ROOT}/src/game/world.cpp
  ${GTA6_ROOT}/src/game/profanity.cpp
  ${GTA6_ROOT}/src/game/stats.cpp
  ${GTA6_ROOT}/src/game/net_p2p.cpp
  ${GTA6_ROOT}/src/game/game.cpp
)
target_include_directories(gta6_core PUBLIC ${GTA6_ROOT}/src)
target_compile_definitions(gta6_core PUBLIC GTA6_ENABLE_NETWORK=0)

# Gradle expects this shared object to be called libmain.so, matching the
# android.app.lib_name metadata in AndroidManifest.xml. raylib's Android
# platform layer supplies android_main(), which calls the game's main().
add_library(main SHARED
  ${GTA6_ROOT}/src/main.cpp
  ${GTA6_ROOT}/src/render/renderer.cpp
  ${GTA6_ROOT}/src/render/ui.cpp
  ${GTA6_ROOT}/src/audio/radio.cpp
)
target_include_directories(main PRIVATE
  ${GTA6_ROOT}/src
  ${ANDROID_NDK}/sources/android/native_app_glue
)
target_link_libraries(main PRIVATE gta6_core raylib log)

# raylib keeps android_native_app_glue inside its static archive. The final
# shared library must force the activity entry point to be linked in.
target_link_options(main PRIVATE "-u" "ANativeActivity_onCreate")
target_compile_options(main PRIVATE -Wall -Wextra)
