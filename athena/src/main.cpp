#include "zobrist/zobrist.hpp"
#include "uci/uci.hpp"

using namespace athena;

int main() {
    Zobrist::init();

    UCI uci;
    uci.loop();

    return 0;
}