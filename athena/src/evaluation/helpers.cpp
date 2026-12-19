#include "evaluation/helpers.hpp"

#include "evaluation/evaluation.hpp"

namespace athena::Evaluation {

constexpr int PHASE_WEIGHTS[6] = {
    0, // Pawn
    1, // Knight
    1, // Bishop
    2, // Rook
    4, // Queen
    0  // King
};

constexpr int MAX_PHASE = 24;

int gamePhase(const Position& position) {
    int phase = 0;

    for (int colour = 0; colour < 2; ++colour) {
        for (int piece = 0; piece < PIECE_TYPES; ++piece) {
            Bitboard pieces = position.pieces[colour * PIECE_TYPES + piece];
            phase += std::popcount(pieces) * PHASE_WEIGHTS[piece];
        }
    }

    return std::min(phase, MAX_PHASE);
}

int interpolate(Score score, int phase) {
    return (score.mg * phase + score.eg * (MAX_PHASE - phase)) / MAX_PHASE;
}

} // namespace athena::Evaluation