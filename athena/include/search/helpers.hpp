#pragma once

#include "chess/chess_types.hpp"
#include "search/context.hpp"

namespace athena::Search {

int evaluateForSideToMove(const Position& position);

int scoreToTT(int score, int ply);
int scoreFromTT(int score, int ply);

int pieceValue(PieceType type);

void orderMoves(const Position& position, MoveList& moves, const SearchContext& context, int ply, const Move* ttMove = nullptr);

} // namespace athena::Search