#include "evaluation/rooks.hpp"

#include "chess/bit.hpp"
#include "evaluation/helpers.hpp"

namespace athena::Evaluation {

constexpr Score OPEN_FILE_BONUS = {
    .mg = 25,
    .eg = 15
};

constexpr Score SEMI_OPEN_FILE_BONUS = {
    .mg = 15,
    .eg = 10
};

Score evaluateRookFiles(const Position& position) {
    Score score{};

    for (int colour = 0; colour < 2; ++colour) {
        Colour side = static_cast<Colour>(colour);
        int sign = side == Colour::White ? 1 : -1;

        Bitboard ownPawns   = position.getPieces(side, PieceType::Pawn);
        Bitboard enemyPawns = position.getPieces(opposite(side), PieceType::Pawn);

        Bitboard rooks = position.getPieces(side, PieceType::Rook);

        while (rooks) {
            Square square = static_cast<Square>(std::countr_zero(rooks));
            rooks &= rooks - 1;

            Bitboard file = fileMask(fileOf(square));

            bool ownPawn   = (ownPawns & file)   != 0;
            bool enemyPawn = (enemyPawns & file) != 0;

            if (ownPawn) {
                continue;
            }

            if (enemyPawn) {
                score.mg += sign * SEMI_OPEN_FILE_BONUS.mg;
                score.eg += sign * SEMI_OPEN_FILE_BONUS.eg;
            } else {
                score.mg += sign * OPEN_FILE_BONUS.mg;
                score.eg += sign * OPEN_FILE_BONUS.eg;
            }
        }
    }

    return score;
}

} // namespace athena::Evaluation