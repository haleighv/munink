# Host build: portable library code and its unit tests. The board firmware
# is the ESP-IDF project in xiao/ and has its own build (scripts/build_xiao.sh).
cmake_minimum_required(VERSION 3.20)        # oldest CMake this file supports
project(munink_fw LANGUAGES C)              # project name; C only for now

set(CMAKE_C_STANDARD 11)                    # build as C11
set(CMAKE_C_STANDARD_REQUIRED ON)

include(FetchContent)                       # lets CMake download dependencies

# --- Third party: the device gets these from ESP-IDF instead ---
# miniz: the device uses the copy in the ESP32-C6 ROM
FetchContent_Declare(miniz
  GIT_REPOSITORY https://github.com/richgel999/miniz.git
  GIT_TAG 3.0.2
)
# cJSON: the device uses the espressif/cjson managed component
FetchContent_Declare(cjson
  GIT_REPOSITORY https://github.com/DaveGamble/cJSON.git
  GIT_TAG v1.7.19
)
set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)             # miniz
set(ENABLE_CJSON_TEST OFF CACHE BOOL "" FORCE)          # cJSON
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
# miniz 3.0.2 (and older cJSON) declare cmake_minimum_required < 3.5, which
# CMake 4 rejects. Let them configure with 3.5 policies; scoped to these two.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)
FetchContent_MakeAvailable(miniz cjson)
unset(CMAKE_POLICY_VERSION_MINIMUM)

# --- Library: portable code (host and MCU) ---
add_library(cli lib/cli.c)                  # command line core (parser, line editing)
target_include_directories(cli PUBLIC lib)
target_compile_options(cli PRIVATE -Wall -Wextra -Wpedantic)

add_library(gzip lib/gzip.c)                # gzip unwrap + tinfl inflate
target_include_directories(gzip PUBLIC lib)
target_link_libraries(gzip PUBLIC miniz)
target_compile_options(gzip PRIVATE -Wall -Wextra -Wpedantic)

add_library(transit lib/transit.c)          # 511 StopMonitoring parser
target_include_directories(transit PUBLIC lib ${cjson_SOURCE_DIR})
target_link_libraries(transit PUBLIC cjson)
target_compile_options(transit PRIVATE -Wall -Wextra -Wpedantic)

add_library(fb lib/fb.c                     # 1-bit framebuffer in SSD1680 RAM layout
    lib/fonts/bold16.c lib/fonts/bold22.c lib/fonts/bold30.c lib/fonts/digits72.c)
target_include_directories(fb PUBLIC lib)
target_compile_options(fb PRIVATE -Wall -Wextra -Wpedantic)

add_library(bus_view lib/bus_view.c)        # arrivals screen layout
target_include_directories(bus_view PUBLIC lib)
target_link_libraries(bus_view PUBLIC fb transit)
target_compile_options(bus_view PRIVATE -Wall -Wextra -Wpedantic)

add_library(config lib/config.c)            # device settings over hal_kvs
target_include_directories(config PUBLIC lib)
target_link_libraries(config PUBLIC hal)
target_compile_options(config PRIVATE -Wall -Wextra -Wpedantic)

add_library(form lib/form.c)                # setup page form decoding, HTML escaping
target_include_directories(form PUBLIC lib)
target_compile_options(form PRIVATE -Wall -Wextra -Wpedantic)

add_library(shake lib/shake.c)              # shake gesture detector
target_include_directories(shake PUBLIC lib)
target_compile_options(shake PRIVATE -Wall -Wextra -Wpedantic)

add_library(charge_policy lib/charge_policy.c)  # charging temperature zones
target_include_directories(charge_policy PUBLIC lib)
target_compile_options(charge_policy PRIVATE -Wall -Wextra -Wpedantic)

add_library(led_pattern lib/led_pattern.c)  # status light: state to color
target_include_directories(led_pattern PUBLIC lib)
target_compile_options(led_pattern PRIVATE -Wall -Wextra -Wpedantic)

add_library(flashlog lib/flashlog.c)        # log records in a ring of flash sectors
target_include_directories(flashlog PUBLIC lib)
target_compile_options(flashlog PRIVATE -Wall -Wextra -Wpedantic)

add_library(button lib/button.c)            # button gestures from the charger's timer
target_include_directories(button PUBLIC lib)
target_compile_options(button PRIVATE -Wall -Wextra -Wpedantic)

# --- Drivers: portable, talk only through lib/hal interfaces ---
add_library(hal INTERFACE)                  # header-only interfaces (spi, gpio, time, accel)
target_include_directories(hal INTERFACE lib/hal)

add_library(adxl362 lib/drivers/adxl362.c)  # accelerometer, wake on motion
target_include_directories(adxl362 PUBLIC lib/drivers)
target_link_libraries(adxl362 PUBLIC hal)
target_compile_options(adxl362 PRIVATE -Wall -Wextra -Wpedantic)

add_library(ssd1680 lib/drivers/ssd1680.c)  # e-paper controller
target_include_directories(ssd1680 PUBLIC lib/drivers)
target_link_libraries(ssd1680 PUBLIC hal)
target_compile_options(ssd1680 PRIVATE -Wall -Wextra -Wpedantic)

# Rev A I2C parts and the headlights: same pattern, one library each
#   bq25180 charger, max17048 fuel gauge, tmp1075 temperature,
#   lis2dw12 accelerometer, headlight RGB over hal_pwm
foreach(driver bq25180 max17048 tmp1075 lis2dw12 headlight)
  add_library(${driver} lib/drivers/${driver}.c)
  target_include_directories(${driver} PUBLIC lib/drivers)
  target_link_libraries(${driver} PUBLIC hal)
  target_compile_options(${driver} PRIVATE -Wall -Wextra -Wpedantic)
endforeach()

# --- Tests: host only ---
include(CTest)                              # enables testing + ctest
FetchContent_Declare(unity
  GIT_REPOSITORY https://github.com/ThrowTheSwitch/Unity.git
  GIT_TAG v2.6.0                            # pin a version so builds are repeatable
)
FetchContent_MakeAvailable(unity)           # creates a target named "unity"

# Tests open fixtures by path, so tell them where tests/data is
set(TEST_DATA_DIR "${CMAKE_CURRENT_SOURCE_DIR}/tests/data")

add_executable(test_cli tests/test_cli.c)
target_link_libraries(test_cli PRIVATE cli unity)
add_test(NAME test_cli COMMAND test_cli)

add_executable(test_gzip tests/test_gzip.c)
target_link_libraries(test_gzip PRIVATE gzip unity)
target_compile_definitions(test_gzip PRIVATE TEST_DATA_DIR="${TEST_DATA_DIR}")
add_test(NAME test_gzip COMMAND test_gzip)

add_executable(test_transit tests/test_transit.c)
target_link_libraries(test_transit PRIVATE transit unity)
target_compile_definitions(test_transit PRIVATE TEST_DATA_DIR="${TEST_DATA_DIR}")
add_test(NAME test_transit COMMAND test_transit)

add_executable(test_fb tests/test_fb.c)
target_link_libraries(test_fb PRIVATE fb unity)
add_test(NAME test_fb COMMAND test_fb)

add_executable(test_bus_view tests/test_bus_view.c)
target_link_libraries(test_bus_view PRIVATE bus_view unity)
add_test(NAME test_bus_view COMMAND test_bus_view)

# Driver tests: fake parts behind the hal interfaces, fake time
add_library(fake_time tests/fake_time.c)
target_include_directories(fake_time PUBLIC tests)
target_link_libraries(fake_time PUBLIC hal)

add_executable(test_adxl362 tests/test_adxl362.c)
target_link_libraries(test_adxl362 PRIVATE adxl362 fake_time unity)
add_test(NAME test_adxl362 COMMAND test_adxl362)

add_executable(test_ssd1680 tests/test_ssd1680.c)
target_link_libraries(test_ssd1680 PRIVATE ssd1680 fake_time unity)
add_test(NAME test_ssd1680 COMMAND test_ssd1680)

add_library(fake_kvs tests/fake_kvs.c)
target_include_directories(fake_kvs PUBLIC tests)
target_link_libraries(fake_kvs PUBLIC hal)

add_executable(test_config tests/test_config.c)
target_link_libraries(test_config PRIVATE config fake_kvs unity)
add_test(NAME test_config COMMAND test_config)

add_executable(test_form tests/test_form.c)
target_link_libraries(test_form PRIVATE form unity)
add_test(NAME test_form COMMAND test_form)

add_executable(test_shake tests/test_shake.c)
target_link_libraries(test_shake PRIVATE shake unity)
add_test(NAME test_shake COMMAND test_shake)

# Rev A drivers against a fake I2C bus (register files with hooks)
add_library(fake_i2c tests/fake_i2c.c)
target_include_directories(fake_i2c PUBLIC tests)
target_link_libraries(fake_i2c PUBLIC hal)

foreach(driver bq25180 max17048 tmp1075 lis2dw12 headlight)
  add_executable(test_${driver} tests/test_${driver}.c)
  target_link_libraries(test_${driver} PRIVATE ${driver} fake_i2c fake_time unity)
  add_test(NAME test_${driver} COMMAND test_${driver})
endforeach()

add_executable(test_charge_policy tests/test_charge_policy.c)
target_link_libraries(test_charge_policy PRIVATE charge_policy unity)
add_test(NAME test_charge_policy COMMAND test_charge_policy)

add_executable(test_led_pattern tests/test_led_pattern.c)
target_link_libraries(test_led_pattern PRIVATE led_pattern unity)
add_test(NAME test_led_pattern COMMAND test_led_pattern)

add_executable(test_button tests/test_button.c)
target_link_libraries(test_button PRIVATE button unity)
add_test(NAME test_button COMMAND test_button)

add_executable(test_flashlog tests/test_flashlog.c)
target_link_libraries(test_flashlog PRIVATE flashlog unity)
add_test(NAME test_flashlog COMMAND test_flashlog)
