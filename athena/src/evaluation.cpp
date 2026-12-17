#include "chess.hpp"
#include "evaluation.hpp"
#include "zobrist.hpp"

/**
 * @todo
 * - Pawns
 *   - Connected pawns
 *   - Protected passing pawns
 *   - Passed pawns candidates
 *   - Races
 *   - King distance
 * - Bishop pairs
 *   - Make bonus depend on whether open or closed
 */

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

static int interpolate(Score score, int phase) {
    return (score.mg * phase + score.eg * (MAX_PHASE - phase)) / MAX_PHASE;
}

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

using PieceSquareTable = std::array<int, 64>;

// Manhattan-distance
static constexpr int centrality(int file, int rank) {
    int distance = std::abs(2 * file - 7) + std::abs(2 * rank - 7);
    return (14 - distance) / 2;
}

static constexpr PieceSquareTable makePST(PieceType piece, bool endgame) {
    PieceSquareTable table{};

    for (int square = 0; square < 64; ++square) {
        int file = fileOf(static_cast<Square>(square));
        int rank = rankOf(static_cast<Square>(square));

        int centre = centrality(file, rank);
        int value  = 0;

        switch (piece) {
            case PieceType::Pawn:
                value = endgame ? rank * 12 + centre * 2 : rank * 7 + centre * 2;
                break;
            
            case PieceType::Knight:
                value = centre * (endgame ? 7 : 8);
                break;

            case PieceType::Bishop:
                value = centre * (endgame ? 6 : 5) + rank;
                break;

            case PieceType::Rook:
                value = rank * (endgame ? 3 : 2) + centre * (endgame ? 2 : 0);
                if (rank == 6) {
                    value += 12;
                }
                break;

            case PieceType::Queen:
                value = centre * (endgame ? 5 : 2);
                break;

            case PieceType::King:
                if (endgame) {
                    value = centre * 10 + rank * 2;
                } else {
                    value = -centre * 8;

                    if (rank == 0) {
                        value += 10;
                    }
                }
                break;

            default:
                break;
        }

        table[square] = value;
    }

    return table;
}

constexpr std::array<PieceSquareTable, 6> MG_PST = {
    makePST(PieceType::Pawn,   false),
    makePST(PieceType::Knight, false),
    makePST(PieceType::Bishop, false),
    makePST(PieceType::Rook,   false),
    makePST(PieceType::Queen,  false),
    makePST(PieceType::King,   false)
};

constexpr std::array<PieceSquareTable, 6> EG_PST = {
    makePST(PieceType::Pawn,   true),
    makePST(PieceType::Knight, true),
    makePST(PieceType::Bishop, true),
    makePST(PieceType::Rook,   true),
    makePST(PieceType::Queen,  true),
    makePST(PieceType::King,   true)
};

constexpr Score BISHOP_PAIR_BONUS = {
    .mg = 30,
    .eg = 45
};

constexpr int MOBILITY_WEIGHTS[6] = {
    0, // Pawn
    4, // Knight
    3, // Bishop
    2, // Rook
    1, // Queen
    0  // King
};

constexpr Score OPEN_FILE_BONUS = {
    .mg = 25,
    .eg = 15
};

constexpr Score SEMI_OPEN_FILE_BONUS = {
    .mg = 15,
    .eg = 10
};

constexpr int PAWN_SHIELD_BONUS = 8;

constexpr int KING_ATTACK_WEIGHTS[6] = {
    1, // Pawn
    2, // Knight
    2, // Bishop
    3, // Rook
    5, // Queen
    0  // King
};

constexpr int KING_OPEN_FILE_PENALTY = 20;
constexpr int KING_SEMI_OPEN_FILE_PENALTY = 10;

constexpr int KING_EXPOSURE_PENALTY = 8;
constexpr int KING_ESCAPE_BONUS = 3;

constexpr int CASTLED_BONUS = 15;
constexpr int CASTLING_RIGHT_BONUS = 5;

static Bitboard kingZone(Square square) {
    Bitboard zone = bit(square);

    int file = fileOf(square);
    int rank = rankOf(square);

    for (int df = -1; df <= 1; ++df) {
        for (int dr = -1; dr <= 1; ++dr) {
            int f = file + df;
            int r = rank + dr;

            if (f < 0 || f >= 8 || r < 0 || r >= 8) {
                continue;
            }

            zone |= bit(makeSquare(f, r));
        }
    }

    return zone;
}

static int evaluatePawnShield(const Position& position, Colour side, Square kingSquare) {
    Bitboard pawns = position.getPieces(side, PieceType::Pawn);

    int direction = side == Colour::White ? 1 : -1;

    int file = fileOf(kingSquare);
    int rank = rankOf(kingSquare) + direction;

    if (rank < 0 || rank >= 8) {
        return 0;
    }

    int bonus = 0;

    for (int df = -1; df <= 1; ++df) {
        int f = file + df;

        if (f < 0 || f >= 8) {
            continue;
        }

        Square square = makeSquare(f, rank);

        if (pawns & bit(square)) {
            bonus += PAWN_SHIELD_BONUS;
        }
    }

    return bonus;
}

static int evaluateKingAttackPressure(const Position& position, Colour enemy, Bitboard zone) {
    Bitboard occupied = position.occupancy();

    int pressure = 0;

    for (int piece = static_cast<int>(PieceType::Pawn); piece <= static_cast<int>(PieceType::Queen); ++piece) {
        PieceType type = static_cast<PieceType>(piece);

        Bitboard pieces = position.getPieces(enemy, type);

        while (pieces) {
            Square square = static_cast<Square>(std::countr_zero(pieces));
            pieces &= pieces - 1;

            Bitboard attacks = 0;

            switch (type) {
                case PieceType::Pawn:
                    attacks = Attacks::pawn(enemy, square);
                    break;

                case PieceType::Knight:
                    attacks = Attacks::knight(square);
                    break;

                case PieceType::Bishop:
                    attacks = Attacks::bishop(square, occupied);
                    break;

                case PieceType::Rook:
                    attacks = Attacks::rook(square, occupied);
                    break;

                case PieceType::Queen:
                    attacks = Attacks::queen(square, occupied);
                    break;

                default:
                    break;
            }

            if (attacks & zone) {
                pressure += KING_ATTACK_WEIGHTS[piece];
            }
        }
    }

    return pressure;
}

static int kingSafetyPenalty(int pressure) {
    int excess = std::max(0, pressure - 2);

    return pressure * 4 + excess * excess * 2;
}

static Bitboard attacksBySide(const Position& position, Colour side) {
    Bitboard occupied = position.occupancy();
    Bitboard attacks = 0;

    for (int piece = 0; piece < PIECE_TYPES; ++piece) {
        PieceType type = static_cast<PieceType>(piece);
        Bitboard pieces = position.getPieces(side, type);

        while (pieces) {
            Square square = static_cast<Square>(std::countr_zero(pieces));
            pieces &= pieces - 1;

            switch (type) {
                case PieceType::Pawn:
                    attacks |= Attacks::pawn(side, square);
                    break;

                case PieceType::Knight:
                    attacks |= Attacks::knight(square);
                    break;

                case PieceType::Bishop:
                    attacks |= Attacks::bishop(square, occupied);
                    break;

                case PieceType::Rook:
                    attacks |= Attacks::rook(square, occupied);
                    break;

                case PieceType::Queen:
                    attacks |= Attacks::queen(square, occupied);
                    break;

                case PieceType::King:
                    attacks |= kingZone(square) & ~bit(square);
                    break;

                default:
                    break;
            }
        }
    }

    return attacks;
}

static Score evaluateMaterial(const Position& position) {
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

static int evaluateKingOpenFiles(const Position& position, Colour side, Square kingSquare) {
    Colour enemy = opposite(side);

    Bitboard ownPawns   = position.getPieces(side, PieceType::Pawn);
    Bitboard enemyPawns = position.getPieces(enemy, PieceType::Pawn);

    Bitboard enemyHeavyPieces = position.getPieces(enemy, PieceType::Rook) | position.getPieces(enemy, PieceType::Queen);

    int kingFile = fileOf(kingSquare);
    int penalty = 0;

    for (int file = std::max(0, kingFile - 1); file <= std::min(7, kingFile + 1); ++file) {

        Bitboard mask = fileMask(file);

        if (ownPawns & mask) {
            continue;
        }

        if (!(enemyHeavyPieces & mask)) {
            continue;
        }

        if (enemyPawns & mask) {
            penalty += KING_SEMI_OPEN_FILE_PENALTY;
        } else {
            penalty += KING_OPEN_FILE_PENALTY;
        }
    }

    return penalty;
}

static int evaluateKingExposure(const Position& position, Colour enemy, Bitboard zone) {
    Bitboard enemyAttacks = attacksBySide(position, enemy);
    int exposedSquares    = std::popcount(enemyAttacks & zone);
    return exposedSquares * KING_EXPOSURE_PENALTY;
}

static int evaluateCastling(const Position& position, Colour side, Square kingSquare) {
    int rank = side == Colour::White ? 0 : 7;
    int file = fileOf(kingSquare);

    int bonus = 0;

    // Castling-right bits:
    // White: K = 1, Q = 2
    // Black: k = 4, q = 8
    uint8_t rightsMask = side == Colour::White ? 0x03 : 0x0C;

    if (position.castlingRights & rightsMask) {
        bonus += CASTLING_RIGHT_BONUS;
    }

    if (rankOf(kingSquare) == rank && (file == 2 || file == 6)) {
        bonus += CASTLED_BONUS;
    }

    return bonus;
}

static constexpr Square relativeSquare(Colour colour, Square square) {
    return colour == Colour::White ? square : square ^ 56;
}

static Score evaluatePieceSquareTables(const Position& position) {
    Score score{};

    for (int colour = 0; colour < 2; ++colour) {
        Colour side = static_cast<Colour>(colour);

        int sign = side == Colour::White ? 1 : -1;

        for (int piece = 0; piece < PIECE_TYPES; ++piece) {
            Bitboard pieces = position.pieces[colour * PIECE_TYPES + piece];

            while (pieces) {
                Square square = static_cast<Square>(std::countr_zero(pieces));
                pieces &= pieces - 1;

                Square relative = relativeSquare(side, square);

                score.mg += sign * MG_PST[piece][relative];
                score.eg += sign * EG_PST[piece][relative];
            }
        }
    }

    return score;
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

            // Isolated pawns are handled separately.
            if ((position.getPieces(side, PieceType::Pawn) & adjacentFilesMask(fileOf(square))) == 0) {
                continue;
            }

            int nextRank = rankOf(square) + direction;

            if (nextRank < 0 || nextRank >= 8) {
                continue;
            }

            Square forward = makeSquare(fileOf(square), nextRank);

            // The pawn must have an empty forward square.
            Bitboard allPawns = position.getPieces(Colour::White, PieceType::Pawn) | position.getPieces(Colour::Black, PieceType::Pawn);
            if (allPawns & bit(forward)) {
                continue;
            }

            // Enemy pawn controls its advance.
            bool attacked = enemyAttacks & bit(forward);

            // No friendly pawn can protect that square.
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

static Score evaluatePawnStructure(const Position& position) {
    Zobrist::Key key = computePawnHash(position);

    std::size_t index = key & (PAWN_HASH_SIZE - 1);

    PawnHashEntry& entry = pawnHashTable[index];

    // hit
    if (entry.valid && entry.key == key) {
        return entry.score;
    }

    // miss
    Score score = evaluatePawnStructureUncached(position);

    entry.key = key;
    entry.score = score;
    entry.valid = true;

    return score;
}

static Score evaluateBishopPair(const Position& position) {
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

static Score evaluateMobility(const Position& position) {
    Score score{};

    Bitboard occupied = position.occupancy();

    for (int colour = 0; colour < 2; ++colour) {
        Colour side = static_cast<Colour>(colour);
        int sign = side == Colour::White ? 1 : -1;

        Bitboard ownPieces = position.occupancy(side);
        int mobility = 0;

        for (int piece = static_cast<int>(PieceType::Knight); piece <= static_cast<int>(PieceType::Queen); ++piece) {
            PieceType type = static_cast<PieceType>(piece);

            Bitboard pieces = position.getPieces(side, type);

            while (pieces) {
                Square square = static_cast<Square>(std::countr_zero(pieces));
                pieces &= pieces - 1;

                Bitboard attacks = 0;

                switch (type) {
                    case PieceType::Knight:
                        attacks = Attacks::knight(square);
                        break;

                    case PieceType::Bishop:
                        attacks = Attacks::bishop(square, occupied);
                        break;

                    case PieceType::Rook:
                        attacks = Attacks::rook(square, occupied);
                        break;

                    case PieceType::Queen:
                        attacks = Attacks::queen(square, occupied);
                        break;

                    default:
                        break;
                }

                attacks &= ~ownPieces;

                mobility += std::popcount(attacks) * MOBILITY_WEIGHTS[piece];
            }
        }

        score.mg += sign * mobility * 3;
        score.eg += sign * mobility * 2;
    }

    return score;
}

static Score evaluateRookFiles(const Position& position) {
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

static Score evaluateKingSafety(const Position& position) {
    Score score{};

    for (int colour = 0; colour < 2; ++colour) {
        Colour side  = static_cast<Colour>(colour);
        Colour enemy = opposite(side);

        int sign = side == Colour::White ? 1 : -1;

        Bitboard king = position.getPieces(side, PieceType::King);

        if (!king) {
            continue;
        }

        Square kingSquare = static_cast<Square>(std::countr_zero(king));

        Bitboard zone = kingZone(kingSquare);

        int shield    = evaluatePawnShield(position, side, kingSquare);
        int pressure  = evaluateKingAttackPressure(position, enemy, zone);
        int exposure  = evaluateKingExposure(position, enemy, zone);
        int openFiles = evaluateKingOpenFiles(position, side, kingSquare);
        int castling  = evaluateCastling(position, side, kingSquare);
        int penalty   = kingSafetyPenalty(pressure);

        int safety = shield + castling - penalty - exposure - openFiles;

        score.mg += sign * safety;
    }

    return score;
}

int evaluate(const Position& position) {
    Score score{};

    score += evaluateMaterial(position);
    score += evaluatePieceSquareTables(position);
    score += evaluatePawnStructure(position);
    score += evaluateBishopPair(position);
    score += evaluateMobility(position);
    score += evaluateRookFiles(position);
    score += evaluateKingSafety(position);

    int phase = gamePhase(position);

    return interpolate(score, phase);
}

} // namespace athena::Evaluate