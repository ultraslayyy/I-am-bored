#pragma once

#include "chess/chess_types.hpp"

namespace athena::Search {

int staticExchangeEvaluation(const Position& position, const Move& move);

} // namespace athena::Search