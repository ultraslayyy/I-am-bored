#pragma once

#include "chess/chess_types.hpp"

#include <cstdint>

namespace athena::Zobrist {

using Key = uint64_t;

void init();

Key computeHash(const Position& position);

Key pieceKey(Colour colour, PieceType piece, Square square);
Key sideKey();
Key castlingKey(uint8_t rights);
Key enPassantKey(Square square);

} // namespace athena::Zobrist