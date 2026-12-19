#pragma once

#include <array>
#include <cstdint>
#include <stdexcept>

namespace athena {

using Bitboard = uint64_t;
using Square   = uint8_t;

constexpr Square NO_SQUARE = 64;

constexpr Bitboard EMPTY =  0ULL;
constexpr Bitboard FULL  = ~0ULL;

enum class Colour : uint8_t {
    White,
    Black
};

enum class PieceType : uint8_t {
    Pawn,
    Knight,
    Bishop,
    Rook,
    Queen,
    King,
    None
};

constexpr int PIECE_TYPES = 6;

struct Piece {
    Colour colour;
    PieceType type;
};

struct Position {
    // white is 0-5
    // black is 6-11
    std::array<Bitboard, 12> pieces{};

    Colour sideToMove = Colour::White;

    // KQkq, bits 0-3
    uint8_t castlingRights = 0;

    Square enPassant = NO_SQUARE;

    uint16_t halfmoveClock = 0;
    uint16_t fullmoveNumber = 1;

    uint64_t hash = 0;

    Bitboard occupancy(Colour colour) const;
    Bitboard occupancy() const;

    Bitboard getPieces(Colour colour, PieceType type) const;
    bool pieceAt(Square square, Piece& result) const;

    bool occupied(Square square) const;
    bool occupied(Square square, Colour colour) const;

    void clear();
};

struct Move {
    uint16_t data = 0;

    static constexpr Move create(Square from, Square to, PieceType promotion = PieceType::None);

    constexpr Square from() const;
    constexpr Square to() const;

    constexpr PieceType promotion() const;
    constexpr bool isPromotion() const;

    constexpr bool operator==(const Move&) const = default;
};

struct MoveList {
    static constexpr size_t CAPACITY = 256;

    std::array<Move, CAPACITY> moves{};
    size_t size = 0;

    void push(Move move);

    const Move* begin() const;
    const Move* end() const;

    const Move& operator[](size_t index) const;
};

struct Undo {
    PieceType capturedPiece = PieceType::None;

    Square capturedSquare = NO_SQUARE;

    uint8_t castlingRights = 0;
    Square enPassant = NO_SQUARE;

    uint16_t halfmoveClock  = 0;
    uint16_t fullmoveNumber = 1;

    Colour sideToMove = Colour::White;

    uint64_t hash = 0;
};

} // namespace athena

#include "chess_types.inl"