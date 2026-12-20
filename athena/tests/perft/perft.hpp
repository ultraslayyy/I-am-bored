#pragma once

#include "chess/chess_types.hpp"

#include <cstdint>
#include <iosfwd>

namespace athena::Test {

uint64_t perft(Position& position, int depth);

void divide(Position& position, int depth, std::ostream& output);

}