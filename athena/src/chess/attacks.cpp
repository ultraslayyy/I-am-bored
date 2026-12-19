#include "chess/attacks.hpp"
#include "chess/bit.hpp"

// Attack tables

namespace athena::Attacks {

static constexpr std::array<std::array<int, 2>, 8> KNIGHT_OFFSETS = {{
    { 1,  2},
    { 2,  1},
    { 2, -1},
    { 1, -2},
    {-1, -2},
    {-2, -1},
    {-2,  1},
    {-1,  2}
}};

static constexpr std::array<std::array<int, 2>, 8> KING_OFFSETS = {{
    { 1,  0},
    { 1,  1},
    { 0,  1},
    {-1,  1},
    {-1,  0},
    {-1, -1},
    { 0, -1},
    { 1, -1}
}};

static constexpr std::array<std::array<int, 2>, 4> BISHOP_DIRECTIONS = {{
    { 1,  1},
    {-1,  1},
    { 1, -1},
    {-1, -1}
}};

static constexpr std::array<std::array<int, 2>, 4> ROOK_DIRECTIONS = {{
    { 1,  0},
    {-1,  0},
    { 0,  1},
    { 0, -1}
}};

static bool validSquare(int file, int rank) {
    return file >= 0 && file < 8 && rank >= 0 && rank < 8;
}

static Bitboard slidingAttacks(Square square, Bitboard occupancy, const auto& directions) {
    Bitboard attacks = 0;

    const int file = fileOf(square);
    const int rank = rankOf(square);

    for (const auto& [df, dr] : directions) {
        int f = file + df;
        int r = rank + dr;

        while (validSquare(f, r)) {
            Square target = makeSquare(f, r);

            attacks |= bit(target);

            if (occupancy & bit(target)) {
                break;
            }

            f += df;
            r += dr;
        }
    }

    return attacks;
}

const Tables& tables() {
    static const Tables instance = [] {
        Tables t;

        for (int square = 0; square < 64; ++square) {
            const int file = fileOf(square);
            const int rank = rankOf(square);

            for (int colour = 0; colour < 2; ++colour) {
                const int direction = colour == 0 ? 1 : -1;

                for (int df : {-1, 1}) {
                    int f = file + df;
                    int r = rank + direction;

                    if (validSquare(f, r)) {
                        t.pawns[colour][square] |= bit(makeSquare(f, r));
                    }
                }
            }

            for (const auto& [df, dr] : KNIGHT_OFFSETS) {
                int f = file + df;
                int r = rank + dr;

                if (validSquare(f, r)) {
                    t.knights[square] |= bit(makeSquare(f, r));
                }
            }

            for (const auto& [df, dr] : KING_OFFSETS) {
                int f = file + df;
                int r = rank + dr;

                if (validSquare(f, r)) {
                    t.kings[square] |= bit(makeSquare(f, r));
                }
            }
        }

        return t;
    }();

    return instance;
}

Bitboard pawn(Colour colour, Square square) {
    return tables().pawns[static_cast<int>(colour)][square];
}

Bitboard knight(Square square) {
    return tables().knights[square];
}

Bitboard king(Square square) {
    return tables().kings[square];
}

Bitboard bishop(Square square, Bitboard occupancy) {
    return slidingAttacks(square, occupancy, BISHOP_DIRECTIONS);
}

Bitboard rook(Square square, Bitboard occupancy) {
    return slidingAttacks(square, occupancy, ROOK_DIRECTIONS);
}

Bitboard queen(Square square, Bitboard occupancy) {
    return bishop(square, occupancy) | rook(square, occupancy);
}

Bitboard from(PieceType type, Colour colour, Square square, Bitboard occupancy) {
    switch (type) {
        case PieceType::Pawn:
            return pawn(colour, square);

        case PieceType::Knight:
            return knight(square);

        case PieceType::Bishop:
            return bishop(square, occupancy);

        case PieceType::Rook:
            return rook(square, occupancy);

        case PieceType::Queen:
            return queen(square, occupancy);

        case PieceType::King:
            return king(square);

        default:
            return 0;
    }
}

} // namespace athena::Attacks