#pragma once

#include "chess_types.hpp"

namespace athena {

constexpr Bitboard bit(Square square);

constexpr int fileOf(Square square);
constexpr int rankOf(Square square);

constexpr Square makeSquare(int file, int rank);

constexpr Colour opposite(Colour colour);

constexpr int pieceIndex(Colour colour, PieceType piece);

} // namespace athena

#include "bit.inl"