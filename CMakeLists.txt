cmake_minimum_required(VERSION 3.16)

set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${CMAKE_CURRENT_LIST_DIR}/version.txt")
file(STRINGS "${CMAKE_CURRENT_LIST_DIR}/version.txt" PROJECT_VER LIMIT_COUNT 1)
string(STRIP "${PROJECT_VER}" PROJECT_VER)
add_compile_definitions(BOCHOY_FIRMWARE_VERSION=\"${PROJECT_VER}\")

include($ENV{IDF_PATH}/tools/cmake/project.cmake)
project(bochoy_grinder_gateway)
