cmake_minimum_required(VERSION 3.20)
project(ps5_devbridge VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)

# Compiler flags for reliable backtrace unwinding and symbols
if(MSVC)
    add_compile_options(/Zi /Oy-)
else()
    add_compile_options(-g -O0 -fno-omit-frame-pointer -Wall -Wextra)
endif()

# Library target
add_subdirectory(client)

# Example target
option(DEVBRIDGE_BUILD_EXAMPLES "Build example applications" ON)
if(DEVBRIDGE_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()
