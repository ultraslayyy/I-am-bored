#pragma once

#include "pawns.hpp"

#include "chess/bit.hpp"

namespace athena::Evaluation {

constexpr Bitboard passedPawnMask(Colour colour, Square square) {
    Bitboard mask = 0;

    int file = fileOf(square);
    int rank = rankOf(square);

    int direction = colour == Colour::White ? 1 : -1;

    for (int f = std::max(0, file - 1); f <= std::min(7, file + 1); ++f) {
        for (int r = rank + direction; r >= 0 && r < 8; r += direction) {
            mask |= bit(makeSquare(f, r));
        }
    }

    return mask;
}

} // athena::Evaluation