#include "evaluation/material.hpp"

namespace athena::Evaluation {

Score evaluateMaterial(const Position& position) {
    int material = 0;

    for (int colour = 0; colour < 2; ++colour) {
        int sign = colour == static_cast<int>(Colour::White) ? 1 : -1;

        for (int piece = 0; piece < PIECE_TYPES; ++piece) {
            Bitboard pieces = position.pieces[colour * PIECE_TYPES + piece];

            int count = std::popcount(pieces);

            material += sign * count * MATERIAL_VALUES[piece];
        }
    }

    return {material, material};
}

} // namespace athena::Evaluation