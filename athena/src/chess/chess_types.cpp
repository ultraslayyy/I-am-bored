#include "chess/chess_types.hpp"
#include "chess/bit.hpp"

namespace athena {

Bitboard Position::occupancy(Colour colour) const {
    Bitboard result = 0;

    for (int i = 0; i < PIECE_TYPES; ++i) {
        result |= pieces[pieceIndex(colour, static_cast<PieceType>(i))];
    }

    return result;
}

Bitboard Position::occupancy() const {
    return occupancy(Colour::White) | occupancy(Colour::Black);
}

Bitboard Position::getPieces(Colour colour, PieceType type) const {
    return pieces[pieceIndex(colour, type)];
}

bool Position::occupied(Square square) const {
    return (occupancy() & bit(square)) != 0;
}

bool Position::occupied(Square square, Colour colour) const {
    return (occupancy(colour) & bit(square)) != 0;
}

bool Position::pieceAt(Square square, Piece& result) const {
    Bitboard mask = bit(square);

    for (int colour = 0; colour < 2; ++colour) {
        for (int type = 0; type < PIECE_TYPES; ++type) {
            if (pieces[colour * PIECE_TYPES + type] & mask) {
                result.colour = static_cast<Colour>(colour);
                result.type = static_cast<PieceType>(type);
                return true;
            }
        }
    }

    return false;
}

void Position::clear() {
    pieces.fill(0);

    sideToMove = Colour::White;
    castlingRights = 0;
    enPassant = NO_SQUARE;

    halfmoveClock = 0;
    fullmoveNumber = 1;
}

void MoveList::push(Move move) {
    if (size >= CAPACITY) {
        throw std::overflow_error("Move list overflow.");
    }

    moves[size++] = move;
}

const Move* MoveList::begin() const {
    return moves.data();
}

const Move* MoveList::end() const {
    return moves.data() + size;
}

const Move& MoveList::operator[](size_t index) const {
    return moves[index];
}

} // namespace athena