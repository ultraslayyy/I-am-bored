#include "evaluation/bishops.hpp"

/**
 * @todo
 * - Bishop pairs
 *   - Make bonus depend on whether open or closed
 */

namespace athena::Evaluation {

constexpr Score BISHOP_PAIR_BONUS = {
    .mg = 30,
    .eg = 45
};

Score evaluateBishopPair(const Position& position) {
    Score score{};

    for (int colour = 0; colour < 2; ++colour) {
        Colour side = static_cast<Colour>(colour);
        int sign = side == Colour::White ? 1 : -1;

        Bitboard bishops = position.getPieces(side, PieceType::Bishop);

        if (std::popcount(bishops) >= 2) {
            score.mg += sign * BISHOP_PAIR_BONUS.mg;
            score.eg += sign * BISHOP_PAIR_BONUS.eg;
        }
    }

    return score;
}

} // namespace athena::Evaluation