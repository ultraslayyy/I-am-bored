#pragma once

#include "bit.hpp"

namespace athena {

constexpr Bitboard bit(Square square) {
    return 1ULL << square;
}

constexpr int fileOf(Square square) {
    return square & 7;
}

constexpr int rankOf(Square square) {
    return square >> 3;
}

constexpr Square makeSquare(int file, int rank) {
    return static_cast<Square>(rank * 8 + file);
}

constexpr Colour opposite(Colour colour) {
    return colour == Colour::White ? Colour::Black : Colour::White;
}

constexpr int pieceIndex(Colour colour, PieceType piece) {
    return static_cast<int>(colour) * PIECE_TYPES + static_cast<int>(piece);
}

} // namespace athena