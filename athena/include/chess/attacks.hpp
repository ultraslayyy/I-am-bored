#pragma once

#include "chess_types.hpp"

#include <array>

namespace athena::Attacks {

struct Tables {
    std::array<std::array<Bitboard, 64>, 2> pawns{};
    std::array<Bitboard, 64> knights{};
    std::array<Bitboard, 64> kings{};
};

const Tables& tables();

Bitboard pawn(Colour colour, Square square);
Bitboard knight(Square square);
Bitboard king(Square square);

Bitboard bishop(Square square, Bitboard occupancy);
Bitboard rook(Square square, Bitboard occupancy);
Bitboard queen(Square square, Bitboard occupancy);

Bitboard from(PieceType type, Colour colour, Square square, Bitboard occupancy);

} // namespace athena::Attacks