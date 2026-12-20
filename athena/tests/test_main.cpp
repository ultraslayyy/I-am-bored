#include "test_framework.hpp"

#include "zobrist/zobrist.hpp"

int main() {
    athena::Zobrist::init();

    return athena::Testing::runAll();
}