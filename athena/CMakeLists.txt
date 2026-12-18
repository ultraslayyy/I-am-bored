cmake_minimum_required(VERSION 3.20)

project(Athena VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_executable(athena
    src/main.cpp
    src/chess.cpp
    src/zobrist.cpp
    src/evaluation.cpp
    src/search.cpp
    src/transposition_table.cpp
    src/uci.cpp
)

target_include_directories(athena PRIVATE src)

if (MSVC)
    target_compile_options(athena PRIVATE /W4 /O2)
else()
    target_compile_options(athena PRIVATE -Wall -Wextra -Wpedantic -O3)
endif()