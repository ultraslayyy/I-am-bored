#pragma once

#include "chess/chess_types.hpp"

#include <array>
#include <string>
#include <cstdint>
#include <stdexcept>

namespace athena {

void printBoard(const Position& position);

std::string moveToUci(Move move);

bool isSquareAttacked(const Position& position, Square square, Colour by);

bool inCheck(const Position& position, Colour color);

Undo makeMove(Position& position, Move move);
void unmakeMove(Position& position, Move move, const Undo& undo);

Undo makeNullMove(Position& position);
void unmakeNullMove(Position& position, const Undo& undo);

void generatePseudoLegalMoves(const Position& position, MoveList& moves);
void generateLegalMoves(const Position& position, MoveList& moves);

} // namespace athena