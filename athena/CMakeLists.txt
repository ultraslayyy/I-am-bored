cmake_minimum_required(VERSION 3.20)

project(Athena VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(athena_core STATIC
    src/chess/attacks.cpp
    src/chess/chess.cpp
    src/chess/chess_types.cpp
    src/chess/fen.cpp

    src/evaluation/bishops.cpp
    src/evaluation/endgame.cpp
    src/evaluation/evaluation.cpp
    src/evaluation/helpers.cpp
    src/evaluation/king.cpp
    src/evaluation/material.cpp
    src/evaluation/mobility.cpp
    src/evaluation/pawns.cpp
    src/evaluation/pst.cpp
    src/evaluation/rooks.cpp

    src/opening/polyglot.cpp

    src/search/context.cpp
    src/search/helpers.cpp
    src/search/negamax.cpp
    src/search/search.cpp
    src/search/see.cpp

    src/tt/transposition_table.cpp

    src/uci/uci.cpp

    src/zobrist/zobrist.cpp
)

target_include_directories(athena_core PUBLIC src include)

add_executable(athena src/main.cpp)

target_link_libraries(athena PRIVATE athena_core)

if (MSVC)
    target_compile_options(athena_core PRIVATE /W4 /O2)
    target_compile_options(athena PRIVATE /W4 /O2)
else()
    target_compile_options(athena_core PRIVATE -Wall -Wextra -Wpedantic -O3)
    target_compile_options(athena PRIVATE -Wall -Wextra -Wpedantic -O3)
endif()

# Testing
include(CTest)

if (BUILD_TESTING)
    add_subdirectory(tests)
endif()