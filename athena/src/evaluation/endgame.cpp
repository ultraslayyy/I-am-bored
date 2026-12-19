#include "evaluation/endgame.hpp"

#include "chess/bit.hpp"
#include "evaluation/pawns.hpp"

#include <algorithm>

namespace athena::Evaluation {

namespace {

constexpr int KING_DISTANCE_BONUS = 5;
constexpr int UNSTOPPABLE_PAWN_BONUS = 30;
constexpr int PAWN_RACE_BONUS = 20;

static int chebyshevDistance(Square a, Square b) {
    return std::max(
        std::abs(fileOf(a) - fileOf(b)),
        std::abs(rankOf(a) - rankOf(b))
    );
}

static Square kingSquare(const Position& position, Colour colour) {
    Bitboard king = position.getPieces(colour, PieceType::King);

    return static_cast<Square>(std::countr_zero(king));
}

static int movesToPromotion(Colour colour, Square square) {
    int relativeRank = colour == Colour::White ? rankOf(square) : 7 - rankOf(square);
    return 7 - relativeRank;
}

static Square promotionSquare(Colour colour, Square pawn) {
    return makeSquare(fileOf(pawn), colour == Colour::White ? 7 : 0);
}

// Does not yet account for king being blocked
static bool kingCanCatchPawn(const Position& position, Colour pawnColour, Square pawn) {
    Colour defender = opposite(pawnColour);

    Square king = kingSquare(position, defender);
    Square promotion = promotionSquare(pawnColour, pawn);

    int pawnMoves = movesToPromotion(pawnColour, pawn);

    int defenderMoves = pawnMoves - (position.sideToMove == defender ? 0 : 1);

    return chebyshevDistance(king, promotion) <= defenderMoves;
}

static Score evaluateKingDistance(const Position& position) {
    Score score{};

    for (int colour = 0; colour < 2; ++colour) {
        Colour side = static_cast<Colour>(colour);
        int sign = side == Colour::White ? 1 : -1;

        Bitboard pawns = position.getPieces(side, PieceType::Pawn);

        Square ownKing = kingSquare(position, side);
        Square enemyKing = kingSquare(position, opposite(side));

        while (pawns) {
            Square pawn = static_cast<Square>(std::countr_zero(pawns));
            pawns &= pawns - 1;

            Bitboard enemyPawns = position.getPieces(opposite(side), PieceType::Pawn);

            if (enemyPawns & passedPawnMask(side, pawn)) {
                continue;
            }

            Square promotion = promotionSquare(side, pawn);

            int ownDistance   = chebyshevDistance(ownKing, promotion);
            int enemyDistance = chebyshevDistance(enemyKing, promotion);

            int advantage = enemyDistance - ownDistance;

            int relativeRank = side == Colour::White ? rankOf(pawn) : 7 - rankOf(pawn);

            int bonus = std::clamp(advantage * KING_DISTANCE_BONUS, -40, 40);

            bonus = bonus * relativeRank / 6;

            score.eg += sign * bonus;
        }
    }

    return score;
}

static Score evaluateUnstoppablePassedPawns(const Position& position) {
    Score score{};

    for (int colour = 0; colour < 2; ++colour) {
        Colour side = static_cast<Colour>(colour);
        int sign = side == Colour::White ? 1 : -1;

        Bitboard pawns      = position.getPieces(side, PieceType::Pawn);
        Bitboard enemyPawns = position.getPieces(opposite(side), PieceType::Pawn);

        while (pawns) {
            Square pawn = static_cast<Square>(std::countr_zero(pawns));
            pawns &= pawns - 1;

            if (enemyPawns & passedPawnMask(side, pawn)) {
                continue;
            }

            if (kingCanCatchPawn(position, side, pawn)) {
                continue;
            }

            score.eg += sign * UNSTOPPABLE_PAWN_BONUS;
        }
    }

    return score;
}

static Score evaluatePawnRace(const Position& position) {
    Score score{};

    Bitboard whitePawns = position.getPieces(Colour::White, PieceType::Pawn);
    Bitboard blackPawns = position.getPieces(Colour::Black, PieceType::Pawn);

    Bitboard whiteEnemyPawns = blackPawns;
    Bitboard blackEnemyPawns = whitePawns;

    int whiteMoves = 8;
    int blackMoves = 8;

    bool whiteHasPasser = false;
    bool blackHasPasser = false;

    while (whitePawns) {
        Square pawn = static_cast<Square>(std::countr_zero(whitePawns));
        whitePawns &= whitePawns - 1;

        if (whiteEnemyPawns & passedPawnMask(Colour::White, pawn)) {
            continue;
        }

        whiteHasPasser = true;
        whiteMoves = std::min(whiteMoves, movesToPromotion(Colour::White, pawn));
    }

    while (blackPawns) {
        Square pawn = static_cast<Square>(std::countr_zero(blackPawns));
        blackPawns &= blackPawns - 1;

        if (blackEnemyPawns & passedPawnMask(Colour::Black, pawn)) {
            continue;
        }

        blackHasPasser = true;
        blackMoves = std::min(blackMoves, movesToPromotion(Colour::Black, pawn));
    }

    if (!whiteHasPasser || !blackHasPasser) {
        return score;
    }

    int whitePlies = 2 * whiteMoves - (position.sideToMove == Colour::White ? 1 : 0);
    int blackPlies = 2 * blackMoves - (position.sideToMove == Colour::Black ? 1 : 0);

    if (whitePlies < blackPlies) {
        score.eg += PAWN_RACE_BONUS;
    } else if (blackPlies < whitePlies) {
        score.eg -= PAWN_RACE_BONUS;
    }

    return score;
}

} // namespace <anonymous>

Score evaluatePassedPawnEndgame(const Position& position) {
    Score score{};

    score += evaluateKingDistance(position);
    score += evaluateUnstoppablePassedPawns(position);
    score += evaluatePawnRace(position);

    return score;
}

} // namespace athena::Evaluation