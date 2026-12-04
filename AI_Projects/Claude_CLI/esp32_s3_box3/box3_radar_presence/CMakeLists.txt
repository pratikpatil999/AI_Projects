cmake_minimum_required(VERSION 3.16)

# Credentials (none needed yet) would live in sdkconfig.secrets (gitignored); loaded only if present.
set(SDKCONFIG_DEFAULTS "sdkconfig.defaults")
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.secrets")
    list(APPEND SDKCONFIG_DEFAULTS "sdkconfig.secrets")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(box3_radar_presence)
