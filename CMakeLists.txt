cmake_minimum_required(VERSION 3.24)

project(gta6_cpp VERSION 1.0.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# raylib and libdatachannel still declare older CMake minimums; CMake 4 needs this.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5 CACHE STRING "" FORCE)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

# Let CI and packagers opt out of network play. The local single-player game
# has no need for WebRTC and can then be built without downloading dependencies.
option(GTA6_ENABLE_NETWORK "Build WebRTC multiplayer support" ON)
option(GTA6_BUILD_P2P_SMOKE_TEST "Build the opt-in Internet peer connection probe" OFF)

include(FetchContent)

# ---------------------------------------------------------------- raylib
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(BUILD_GAMES OFF CACHE BOOL "" FORCE)
set(CUSTOMIZE_BUILD OFF CACHE BOOL "" FORCE)
set(SUPPORT_MODULE_RSHAPES ON CACHE BOOL "" FORCE)
set(SUPPORT_MODULE_RTEXT ON CACHE BOOL "" FORCE)
set(SUPPORT_MODULE_RTEXTURES ON CACHE BOOL "" FORCE)
set(SUPPORT_MODULE_RMODELS ON CACHE BOOL "" FORCE)
set(SUPPORT_MODULE_RAUDIO ON CACHE BOOL "" FORCE)

FetchContent_Declare(
  raylib
  URL https://github.com/raysan5/raylib/archive/refs/tags/5.5.tar.gz
  DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)

# ---------------------------------------------------------------- dependencies
FetchContent_MakeAvailable(raylib)
if(GTA6_ENABLE_NETWORK)
  # WebRTC provides ICE/STUN NAT traversal and encrypted peer-to-peer data
  # channels. PeerJS Cloud is used only to exchange room signaling messages.
  set(NO_MEDIA ON CACHE BOOL "" FORCE)
  set(NO_EXAMPLES ON CACHE BOOL "" FORCE)
  set(NO_TESTS ON CACHE BOOL "" FORCE)
  set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(
    libdatachannel
    GIT_REPOSITORY https://github.com/paullouisageneau/libdatachannel.git
    GIT_TAG v0.25.0
    GIT_SHALLOW TRUE
    GIT_SUBMODULES_RECURSE TRUE
  )
  FetchContent_MakeAvailable(libdatachannel)

  # usrsctp uses the min/max macros from Windows headers. libdatachannel sets
  # NOMINMAX globally, so restore those macros for this C-only dependency on MinGW.
  if(MINGW AND TARGET usrsctp)
    target_compile_options(usrsctp PRIVATE -UNOMINMAX)
  endif()

  FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
  )
  FetchContent_MakeAvailable(nlohmann_json)
endif()

# ------------------------------------------------------------------ core
add_library(gta6_core STATIC
  src/game/math.cpp
  src/game/world.cpp
  src/game/profanity.cpp
  src/game/stats.cpp
  src/game/net_p2p.cpp
  src/game/game.cpp
)
target_include_directories(gta6_core PUBLIC src)
if(GTA6_ENABLE_NETWORK)
  target_link_libraries(gta6_core PUBLIC
    LibDataChannel::LibDataChannelStatic
    nlohmann_json::nlohmann_json
  )
  target_compile_definitions(gta6_core PUBLIC GTA6_ENABLE_NETWORK=1)
else()
  target_compile_definitions(gta6_core PUBLIC GTA6_ENABLE_NETWORK=0)
endif()
if(WIN32)
  target_link_libraries(gta6_core PUBLIC ws2_32)
endif()

# ------------------------------------------------------------------- app
add_executable(gta6
  src/main.cpp
  src/render/renderer.cpp
  src/render/ui.cpp
  src/audio/radio.cpp
)
target_include_directories(gta6 PRIVATE src)
target_link_libraries(gta6 PRIVATE gta6_core raylib)
if(WIN32)
  target_link_libraries(gta6 PRIVATE winmm gdi32 opengl32 shell32)
endif()
if(MINGW)
  target_link_options(gta6 PRIVATE -static)
endif()
if(WIN32)
  set_target_properties(gta6 PROPERTIES WIN32_EXECUTABLE TRUE)
endif()
if(APPLE)
  target_link_libraries(gta6 PRIVATE "-framework IOKit" "-framework Cocoa" "-framework OpenGL")
endif()
if(UNIX AND NOT APPLE)
  target_link_libraries(gta6 PRIVATE pthread dl rt m)
endif()

# ------------------------------------------------------------------ tests
add_executable(gta6_selftest tests/selftest.cpp)
target_include_directories(gta6_selftest PRIVATE src)
target_link_libraries(gta6_selftest PRIVATE gta6_core)
if(WIN32)
  target_link_libraries(gta6_selftest PRIVATE ws2_32)
endif()
if(MINGW)
  target_link_options(gta6_selftest PRIVATE -static)
endif()

enable_testing()
add_test(NAME selftest COMMAND gta6_selftest)

if(GTA6_ENABLE_NETWORK AND GTA6_BUILD_P2P_SMOKE_TEST)
  add_executable(gta6_p2p_smoke tests/p2p_smoke.cpp)
  target_include_directories(gta6_p2p_smoke PRIVATE src)
  target_link_libraries(gta6_p2p_smoke PRIVATE gta6_core)
  if(WIN32)
    target_link_libraries(gta6_p2p_smoke PRIVATE ws2_32)
  endif()
  if(MINGW)
    target_link_options(gta6_p2p_smoke PRIVATE -static)
  endif()
endif()
