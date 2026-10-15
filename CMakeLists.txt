cmake_minimum_required(VERSION 3.16)

# Local, uncommitted settings (Wi-Fi credentials) are merged into the defaults when
# present. The spare board / test bench build passes its own list (see build.sh).
if(NOT DEFINED SDKCONFIG_DEFAULTS)
    set(SDKCONFIG_DEFAULTS "sdkconfig.defaults")
    if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.secrets")
        list(APPEND SDKCONFIG_DEFAULTS "sdkconfig.secrets")
    endif()
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(pytanyano)
