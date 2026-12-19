#include "evaluation/pawns.hpp"

#include "chess/attacks.hpp"
#include "chess/bit.hpp"
#include "evaluation/helpers.hpp"
#include "zobrist/zobrist.hpp"

namespace athena::Evaluation {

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

constexpr int PASSED_PAWN_MG[8] = {
    0,  5, 10, 20, 35, 55, 85, 0
};

constexpr int PASSED_PAWN_EG[8] = {
    0, 10, 20, 35, 60, 100, 160, 0
};

constexpr int PROTECTED_PASSED_PAWN_MG = 8;
constexpr int PROTECTED_PASSED_PAWN_EG = 15;

static Score evaluatePassedPawns(const Position& position) {
    Score score{};

    for (int colour = 0; colour < 2; ++colour) {
        Colour side = static_cast<Colour>(colour);
        int sign = side == Colour::White ? 1 : -1;

        Bitboard pawns      = position.getPieces(side, PieceType::Pawn);
        Bitboard enemyPawns = position.getPieces(opposite(side), PieceType::Pawn);

        Bitboard friendlyAttacks = pawnAttacks(position, side);

        while (pawns) {
            Square square = static_cast<Square>(std::countr_zero(pawns));
            pawns &= pawns - 1;

            if (enemyPawns & passedPawnMask(side, square)) {
                continue;
            }

            int relativeRank = side == Colour::White ? rankOf(square) : 7 - rankOf(square);

            score.mg += sign * PASSED_PAWN_MG[relativeRank];
            score.eg += sign * PASSED_PAWN_EG[relativeRank];

            if (friendlyAttacks & bit(square)) {
                score.mg += sign * PROTECTED_PASSED_PAWN_MG;
                score.eg += sign * PROTECTED_PASSED_PAWN_EG;
            }
        }
    }

    return score;
}


constexpr int CANDIDATE_PASSED_PAWN_MG[8] = {
    0, 2, 4, 7, 12, 20, 32, 0
};

constexpr int CANDIDATE_PASSED_PAWN_EG[8] = {
    0, 4, 8, 14, 24, 40, 64, 0
};

static Score evaluateCandidatePassedPawns(const Position& position) {
    Score score{};

    for (int colour = 0; colour < 2; ++colour) {
        Colour side = static_cast<Colour>(colour);
        int sign = side == Colour::White ? 1 : -1;

        Bitboard pawns      = position.getPieces(side, PieceType::Pawn);
        Bitboard enemyPawns = position.getPieces(opposite(side), PieceType::Pawn);

        Bitboard friendlyAttacks = pawnAttacks(position, side);

        while (pawns) {
            Square square = static_cast<Square>(std::countr_zero(pawns));
            pawns &= pawns - 1;

            Bitboard passedMask = passedPawnMask(side, square);

            if (!(enemyPawns & passedMask)) {
                continue;
            }

            if (enemyPawns & fileMask(fileOf(square)) & passedMask) {
                continue;
            }

            Bitboard enemyBlockers =
                enemyPawns & passedMask & ~fileMask(fileOf(square));

            int enemyCount = std::popcount(enemyBlockers);

            int friendlySupport = std::popcount(friendlyAttacks & bit(square));

            if (friendlySupport == 0 || friendlySupport < enemyCount) {
                continue;
            }

            int relativeRank = side == Colour::White ? rankOf(square) : 7 - rankOf(square);

            score.mg += sign * CANDIDATE_PASSED_PAWN_MG[relativeRank];
            score.eg += sign * CANDIDATE_PASSED_PAWN_EG[relativeRank];
        }
    }

    return score;
}

constexpr int CONNECTED_PAWN_MG[8] = {
    0, 2, 4, 6, 9, 12, 15, 0
};

constexpr int CONNECTED_PAWN_EG[8] = {
    0, 3, 5, 8, 12, 17, 22, 0
};

static Score evaluateConnectedPawns(const Position& position) {
    Score score{};

    for (int colour = 0; colour < 2; ++colour) {
        Colour side = static_cast<Colour>(colour);
        int sign = side == Colour::White ? 1 : -1;

        Bitboard pawns   = position.getPieces(side, PieceType::Pawn);
        Bitboard attacks = pawnAttacks(position, side);

        Bitboard allPawns = pawns;

        while (pawns) {
            Square square = static_cast<Square>(std::countr_zero(pawns));
            pawns &= pawns - 1;

            int file = fileOf(square);
            int rank = rankOf(square);

            bool supported = attacks & bit(square);

            bool phalanx = false;

            if (file > 0) {
                phalanx |= allPawns & bit(makeSquare(file - 1, rank));
            }

            if (file < 7) {
                phalanx |= allPawns & bit(makeSquare(file + 1, rank));
            }

            if (!supported && !phalanx) {
                continue;
            }

            int relativeRank = side == Colour::White ? rank : 7 - rank;

            score.mg += sign * CONNECTED_PAWN_MG[relativeRank];
            score.eg += sign * CONNECTED_PAWN_EG[relativeRank];
        }
    }

    return score;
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
    score += evaluateCandidatePassedPawns(position);
    score += evaluateConnectedPawns(position);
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