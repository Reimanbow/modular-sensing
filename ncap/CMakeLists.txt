cmake_minimum_required(VERSION 3.16)

# Components shared with the TIM project
set(EXTRA_COMPONENT_DIRS "${CMAKE_CURRENT_LIST_DIR}/../components")

# Common defaults first, then NCAP-specific ones (later files win)
set(SDKCONFIG_DEFAULTS
    "${CMAKE_CURRENT_LIST_DIR}/../sdkconfig.defaults"
    "${CMAKE_CURRENT_LIST_DIR}/sdkconfig.defaults")

# Local overrides such as the Thread network key (not in git; see
# sdkconfig.defaults.local.example). Applied only when sdkconfig is created.
if(EXISTS "${CMAKE_CURRENT_LIST_DIR}/../sdkconfig.defaults.local")
    list(APPEND SDKCONFIG_DEFAULTS "${CMAKE_CURRENT_LIST_DIR}/../sdkconfig.defaults.local")
endif()

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(ncap)
