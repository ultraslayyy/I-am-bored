#pragma once

#include "chess_types.hpp"

namespace athena {

Position fromFen(std::string_view fen);
std::string toFen(const Position& pos);

} // namespace athena