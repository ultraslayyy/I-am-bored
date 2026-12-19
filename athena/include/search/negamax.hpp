#pragma once

#include "chess/chess_types.hpp"
#include "search/context.hpp"
#include "search/search.hpp"

namespace athena::Search {

bool negamax(Position& position, int depth, int ply, int alpha, int beta, SearchContext& context, TranspositionTable& tt, int& result, bool allowNullMove = true);

bool isTacticalMove(const Position& position, const Move& move);

} // namespace athena::Search