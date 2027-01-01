# munink rev A bring-up app: a standalone console for testing a new board.
# Not the product firmware. Flash it, test, then flash the real firmware.
cmake_minimum_required(VERSION 3.16)
include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(munink_bringup)
