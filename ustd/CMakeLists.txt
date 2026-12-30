cmake_minimum_required(VERSION 3.20)

project(
    UltraSTD
    VERSION 0.1.0
    DESCRIPTION "A from-scratch C++ STL implementation"
    LANGUAGES CXX
)

option(USTD_BUILD_TESTS      "Build unit tests" OFF)
option(USTD_BUILD_BENCHMARKS "Build benchmarks" OFF)

add_library(ustd_memory STATIC src/memory/memory.cpp)

add_library(ustd::memory ALIAS ustd_memory)

target_include_directories(ustd_memory
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
)

target_compile_features(ustd_memory PUBLIC cxx_std_17)

set_target_properties(ustd_memory PROPERTIES
    CXX_EXTENSIONS OFF
)

if(MSVC)
    target_compile_options(ustd_memory PRIVATE
        /W4
        /permissive-
        /Zc:__cplusplus
    )
else()
    target_compile_options(ustd_memory PRIVATE
        -Wall
        -Wextra
        -Wpedantic
        -Wconversion
        -Wshadow
    )
endif()