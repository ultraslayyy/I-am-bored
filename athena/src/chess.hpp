#pragma once

#include "chess_types.hpp"

#include <array>
#include <string>
#include <cstdint>
#include <stdexcept>

namespace athena {

constexpr Bitboard bit(Square square) {
    return 1ULL << square;
}

constexpr int fileOf(Square square) {
    return square & 7;
}

constexpr int rankOf(Square square) {
    return square >> 3;
}

constexpr Square makeSquare(int file, int rank) {
    return static_cast<Square>(rank * 8 + file);
}

constexpr Colour opposite(Colour colour) {
    return colour == Colour::White ? Colour::Black : Colour::White;
}

constexpr int pieceIndex(Colour colour, PieceType piece) {
    return static_cast<int>(colour) * PIECE_TYPES + static_cast<int>(piece);
}

namespace Attacks {

struct Tables {
    std::array<std::array<Bitboard, 64>, 2> pawns{};
    std::array<Bitboard, 64> knights{};
    std::array<Bitboard, 64> kings{};
};

const Tables& tables();

Bitboard pawn(Colour colour, Square square);
Bitboard knight(Square square);
Bitboard king(Square square);

Bitboard bishop(Square square, Bitboard occupancy);
Bitboard rook(Square square, Bitboard occupancy);
Bitboard queen(Square square, Bitboard occupancy);

Bitboard from(PieceType type, Colour colour, Square square, Bitboard occupancy);

} // namespace Attacks

Position fromFen(std::string_view fen);
std::string toFen(const Position& position);

void printBoard(const Position& position);

void generatePseudoLegalMoves(const Position& position, MoveList& moves);

std::string moveToUci(Move move);

bool isSquareAttacked(const Position& position, Square square, Colour by);

bool inCheck(const Position& position, Colour color);

Undo makeMove(Position& position, Move move);

void unmakeMove(Position& position, Move move, const Undo& undo);

void generateLegalMoves(const Position& position, MoveList& moves);

} // namespace athena