# Host build: portable library code and its unit tests. The board firmware
# is the ESP-IDF project in xiao/ and has its own build (scripts/build_xiao.sh).
cmake_minimum_required(VERSION 3.20)        # oldest CMake this file supports
project(munink_fw LANGUAGES C)              # project name; C only for now

set(CMAKE_C_STANDARD 11)                    # build as C11
set(CMAKE_C_STANDARD_REQUIRED ON)

# --- Library: portable code (host and MCU) ---
add_library(cli lib/cli.c)                  # command line core (parser, line editing)
target_include_directories(cli PUBLIC lib)
target_compile_options(cli PRIVATE -Wall -Wextra -Wpedantic)

# --- Tests: host only ---
include(CTest)                              # enables testing + ctest
include(FetchContent)                       # lets CMake download Unity
FetchContent_Declare(unity
  GIT_REPOSITORY https://github.com/ThrowTheSwitch/Unity.git
  GIT_TAG v2.6.0                            # pin a version so builds are repeatable
)
FetchContent_MakeAvailable(unity)           # creates a target named "unity"

add_executable(test_cli tests/test_cli.c)
target_link_libraries(test_cli PRIVATE cli unity)
add_test(NAME test_cli COMMAND test_cli)
