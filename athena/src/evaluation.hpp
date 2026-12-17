#pragma once

#include "chess_types.hpp"

namespace athena::Evaluation {

// In Centipawns
constexpr int MATERIAL_VALUES[6] = {
    100, // Pawn
    320, // Knight
    330, // Bishop
    500, // Rook
    900, // Queen
    0    // King
};

struct Score {
    int mg = 0;
    int eg = 0;

    constexpr Score& operator+=(Score other) {
        mg += other.mg;
        eg += other.eg;
        return *this;
    }
};

int evaluate(const Position& position);

int gamePhase(const Position& position);

}