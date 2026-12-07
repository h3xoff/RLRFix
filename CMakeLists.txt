cmake_minimum_required(VERSION 3.24)
project(RLRFix VERSION 1.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# Static CRT: the .asi must not depend on a VC++ redistributable being installed.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
  message(FATAL_ERROR "RLRFix must be built for x64")
endif()

include(FetchContent)
set(SAFETYHOOK_FETCH_ZYDIS ON CACHE BOOL "" FORCE)
FetchContent_Declare(safetyhook
  GIT_REPOSITORY https://github.com/cursey/safetyhook.git
  GIT_TAG v0.6.4)
FetchContent_MakeAvailable(safetyhook)

add_compile_options(/W4 /permissive- /utf-8 /EHsc)
add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS)

# ---- game-independent helpers: AOB scanner, PE helpers, signature table, guarded memory, log, Win32 ----
add_library(rlr_common STATIC
  src/common/pattern.cpp
  src/common/pe_image.cpp
  src/common/signatures.cpp
  src/common/memory.cpp
  src/common/win.cpp
  src/common/log.cpp)
target_include_directories(rlr_common PUBLIC src/common)

# ---- the mod (loaded by Ultimate ASI Loader) ----
add_library(RLRFix SHARED
  src/fix/main.cpp
  src/fix/config.cpp
  src/fix/framerate.cpp
  src/fix/ultrawide.cpp
  src/fix/interpolation.cpp
  src/fix/movie.cpp
  src/fix/intro.cpp
  src/fix/postfx.cpp
  src/fix/results.cpp)
target_include_directories(RLRFix PRIVATE src/fix)
target_link_libraries(RLRFix PRIVATE rlr_common safetyhook::safetyhook)
target_compile_definitions(RLRFix PRIVATE RLRFIX_VERSION="${PROJECT_VERSION}")
set_target_properties(RLRFix PROPERTIES SUFFIX ".asi")

# ---- offline tests ----
enable_testing()
add_executable(rlr_tests tests/tests.cpp src/fix/config.cpp src/fix/movie.cpp)
target_include_directories(rlr_tests PRIVATE src/fix)
target_link_libraries(rlr_tests PRIVATE rlr_common safetyhook::safetyhook)
add_test(NAME unit COMMAND rlr_tests --unit)

# Optional: check every signature against your copy of the game (run after each game update), e.g.
#   cmake -DRLR_GAME_EXE="C:/.../Rayman Legends Retold/RaymanLegendsRetold_steam.exe" ...
set(RLR_GAME_EXE "" CACHE FILEPATH "Game executable used by the signature test (optional)")
if(RLR_GAME_EXE AND EXISTS "${RLR_GAME_EXE}")
  add_test(NAME signatures_vs_exe COMMAND rlr_tests --exe "${RLR_GAME_EXE}")
endif()
