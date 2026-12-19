#include "evaluation/pawns.hpp"

#include "chess/attacks.hpp"
#include "chess/bit.hpp"
#include "evaluation/helpers.hpp"
#include "zobrist/zobrist.hpp"

/**
 * @todo
 * - Pawns
 *   - Connected pawns
 *   - Protected passing pawns
 *   - Passed pawns candidates
 *   - Races
 *   - King distance
 */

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

constexpr std::size_t PAWN_HASH_SIZE = 1 << 16;

struct PawnHashEntry {
    Zobrist::Key key = 0;
    Score score{};
    bool valid = false;
};

// 1.5 MiB
static std::array<PawnHashEntry, PAWN_HASH_SIZE> pawnHashTable{};

static Zobrist::Key computePawnHash(const Position& position) {
    Zobrist::Key key = 0;

    for (int colour = 0; colour < 2; ++colour) {
        Colour side = static_cast<Colour>(colour);

        Bitboard pawns = position.getPieces(side, PieceType::Pawn);

        while (pawns) {
            Square square = static_cast<Square>(std::countr_zero(pawns));
            pawns &= pawns - 1;

            key ^= Zobrist::pieceKey(side, PieceType::Pawn, square);
        }
    }

    return key;
}

static Score evaluateDoubledPawns(const Position& position) {
    Score score{};

    for (int colour = 0; colour < 2; ++colour) {
        Colour side = static_cast<Colour>(colour);
        int sign = side == Colour::White ? 1 : -1;

        Bitboard pawns = position.getPieces(side, PieceType::Pawn);

        for (int file = 0; file < 8; ++file) {
            int count = std::popcount(pawns & fileMask(file));

            if (count > 1) {
                int extra = count - 1;

                score.mg -= sign * extra * 12;
                score.eg -= sign * extra * 16;
            }
        }
    }

    return score;
}

static Score evaluateIsolatedPawns(const Position& position) {
    Score score{};

    for (int colour = 0; colour < 2; ++colour) {
        Colour side = static_cast<Colour>(colour);
        int sign = side == Colour::White ? 1 : -1;

        Bitboard pawns = position.getPieces(side, PieceType::Pawn);

        for (int square = 0; square < 64; ++square) {
            Square sq = static_cast<Square>(square);

            if (!(pawns & bit(sq))) {
                continue;
            }

            Bitboard neighbours = adjacentFilesMask(fileOf(sq));

            if (!(pawns & neighbours)) {
                score.mg -= sign * 12;
                score.eg -= sign * 16;
            }
        }
    }

    return score;
}

constexpr int PASSED_PAWN_MG[8] = {
    0,  5, 10, 20, 35, 55, 85, 0
};

constexpr int PASSED_PAWN_EG[8] = {
    0, 10, 20, 35, 60, 100, 160, 0
};

static Score evaluatePassedPawns(const Position& position) {
    Score score{};

    for (int colour = 0; colour < 2; ++colour) {
        Colour side = static_cast<Colour>(colour);
        int sign = side == Colour::White ? 1 : -1;

        Bitboard pawns = position.getPieces(side, PieceType::Pawn);
        Bitboard enemyPawns =
            position.getPieces(opposite(side), PieceType::Pawn);

        while (pawns) {
            Square square = static_cast<Square>(std::countr_zero(pawns));

            pawns &= pawns - 1;

            if (enemyPawns & passedPawnMask(side, square)) {
                continue;
            }

            int relativeRank = side == Colour::White ? rankOf(square) : 7 - rankOf(square);

            score.mg += sign * PASSED_PAWN_MG[relativeRank];
            score.eg += sign * PASSED_PAWN_EG[relativeRank];
        }
    }

    return score;
}

static Bitboard pawnAttacks(const Position& position, Colour colour) {
    Bitboard pawns = position.getPieces(colour, PieceType::Pawn);
    Bitboard attacks = 0;

    while (pawns) {
        Square square = static_cast<Square>(std::countr_zero(pawns));
        pawns &= pawns - 1;

        attacks |= Attacks::pawn(colour, square);
    }

    return attacks;
}

static Score evaluateBackwardPawns(const Position& position) {
    Score score{};

    for (int colour = 0; colour < 2; ++colour) {
        Colour side = static_cast<Colour>(colour);
        Colour enemy = opposite(side);

        int sign = side == Colour::White ? 1 : -1;
        int direction = side == Colour::White ? 1 : -1;

        Bitboard pawns = position.getPieces(side, PieceType::Pawn);
        Bitboard enemyAttacks = pawnAttacks(position, enemy);
        Bitboard friendlyAttacks = pawnAttacks(position, side);

        while (pawns) {
            Square square = static_cast<Square>(std::countr_zero(pawns));
            pawns &= pawns - 1;

            // isolated pawns
            if ((position.getPieces(side, PieceType::Pawn) & adjacentFilesMask(fileOf(square))) == 0) {
                continue;
            }

            int nextRank = rankOf(square) + direction;

            if (nextRank < 0 || nextRank >= 8) {
                continue;
            }

            Square forward = makeSquare(fileOf(square), nextRank);

            // pawn must have empty forward square
            Bitboard allPawns = position.getPieces(Colour::White, PieceType::Pawn) | position.getPieces(Colour::Black, PieceType::Pawn);
            if (allPawns & bit(forward)) {
                continue;
            }

            bool attacked = enemyAttacks & bit(forward);

            bool unsupported = !(friendlyAttacks & bit(forward));

            if (attacked && unsupported) {
                score.mg -= sign * 10;
                score.eg -= sign * 14;
            }
        }
    }

    return score;
}

static Score evaluatePawnIslands(const Position& position) {
    Score score{};

    for (int colour = 0; colour < 2; ++colour) {
        Colour side = static_cast<Colour>(colour);
        int sign = side == Colour::White ? 1 : -1;

        Bitboard pawns = position.getPieces(side, PieceType::Pawn);

        int islands = 0;
        bool previousOccupied = false;

        for (int file = 0; file < 8; ++file) {
            bool occupied = (pawns & fileMask(file)) != 0;

            if (occupied && !previousOccupied) {
                ++islands;
            }

            previousOccupied = occupied;
        }

        if (islands > 1) {
            int penalty = (islands - 1);

            score.mg -= sign * penalty * 8;
            score.eg -= sign * penalty * 10;
        }
    }

    return score;
}

static Score evaluatePawnStructureUncached(const Position& position) {
    Score score{};

    score += evaluateDoubledPawns(position);
    score += evaluateIsolatedPawns(position);
    score += evaluatePassedPawns(position);
    score += evaluateBackwardPawns(position);
    score += evaluatePawnIslands(position);

    return score;
}

Score evaluatePawnStructure(const Position& position) {
    Zobrist::Key key = computePawnHash(position);

    std::size_t index = key & (PAWN_HASH_SIZE - 1);

    PawnHashEntry& entry = pawnHashTable[index];

    // cache hit
    if (entry.valid && entry.key == key) {
        return entry.score;
    }

    // cache miss
    Score score = evaluatePawnStructureUncached(position);

    entry.key = key;
    entry.score = score;
    entry.valid = true;

    return score;
}

} // namespace athena::Evaluation