cmake_minimum_required(VERSION 3.20)
project(FarCry3R36SBootstrap VERSION 0.1.0 LANGUAGES C CXX)
include(CTest)

if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "The R36S bootstrap target must be built for Linux.")
endif()

add_subdirectory(platform/r36s)
