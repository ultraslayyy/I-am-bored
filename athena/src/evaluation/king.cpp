#include "evaluation/king.hpp"

#include "chess/attacks.hpp"
#include "chess/bit.hpp"
#include "evaluation/helpers.hpp"

namespace athena::Evaluation {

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

Score evaluateKingSafety(const Position& position) {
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

} // namespace athena::Evaluation