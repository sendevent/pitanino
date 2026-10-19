# Hardware self-test for the wired board (tools/selftest/README.md): its own small app,
# flashed instead of the instrument and replaced by it again afterwards
cmake_minimum_required(VERSION 3.16)

set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../../components/touch_cal")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(pyt_selftest)
