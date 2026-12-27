cmake_minimum_required(VERSION 3.20)
project(sidecartridge VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

option(SC_BUILD_APP   "Build the SDL2 application" ON)
option(SC_BUILD_TOOLS "Build command-line tools (offline render)" ON)
option(SC_BUILD_TESTS "Build and register tests" ON)
option(SC_FETCH_SDL2  "Download and build SDL2 when it is not installed" OFF)
option(SC_WERROR      "Treat warnings as errors" OFF)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release)
endif()

# Shared warning flags. Link sc_warnings privately from every first-party target.
add_library(sc_warnings INTERFACE)
if(MSVC)
  target_compile_options(sc_warnings INTERFACE /W4 /utf-8 $<$<BOOL:${SC_WERROR}>:/WX>)
  target_compile_definitions(sc_warnings INTERFACE _CRT_SECURE_NO_WARNINGS)
else()
  target_compile_options(sc_warnings INTERFACE -Wall -Wextra -Wpedantic -Wshadow
    $<$<BOOL:${SC_WERROR}>:-Werror>)
endif()

add_subdirectory(core)
add_subdirectory(tools/print)
add_subdirectory(tools/song)
add_subdirectory(tools/stylenotes)
add_subdirectory(tools/bench)

if(SC_BUILD_TOOLS)
  add_subdirectory(tools/render)
  add_subdirectory(tools/bandgen)
  add_subdirectory(tools/pcmgen)
  add_subdirectory(tools/samplegen)
endif()

if(SC_BUILD_APP)
  add_subdirectory(platform)
endif()

if(SC_BUILD_TESTS)
  enable_testing()
  add_subdirectory(tests)
endif()
