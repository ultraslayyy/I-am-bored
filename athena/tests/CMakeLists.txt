add_executable(athena_tests
    test_main.cpp

    perft/perft.cpp
    perft/test_perft.cpp
)

target_link_libraries(athena_tests PRIVATE athena_core)

if (MSVC)
    target_compile_options(athena_tests PRIVATE /W4 /O2)
else()
    target_compile_options(athena_tests PRIVATE -Wall -Wextra -Wpedantic -O3)
endif()

add_test(
    NAME athena_tests
    COMMAND athena_tests
)