#pragma once

#include "chess/bit.hpp"

namespace athena::Evaluation {

constexpr Bitboard fileMask(int file) {
    Bitboard mask = 0;

    for (int rank = 0; rank < 8; ++rank) {
        mask |= bit(makeSquare(file, rank));
    }

    return mask;
}

constexpr Bitboard adjacentFilesMask(int file) {
    Bitboard mask = 0;

    if (file > 0) {
        mask |= fileMask(file - 1);
    }

    if (file < 7) {
        mask |= fileMask(file + 1);
    }

    return mask;
}

} // namespace athena::Evaluation