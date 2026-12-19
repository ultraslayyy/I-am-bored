#include "zobrist/zobrist.hpp"

#include <bit>
#include <random>

#include "chess/bit.hpp"

namespace athena::Zobrist {

constexpr uint64_t SEED = 0x9E3779B97F4A7C15ULL;

struct ZobristKeys {
    std::array<std::array<Key, 64>, 12> pieces{};

    Key sideToMove = 0;

    std::array<Key, 16> castling{};
    std::array<Key, 8>  enPassant{};
};

ZobristKeys keys;
bool initialised = false;

static void generateKeys() {
    std::mt19937_64 rng(SEED);

    auto generate = [&]() -> Key {
        return rng();
    };

    for (auto& piece : keys.pieces) {
        for (Key& key : piece) {
            key = generate();
        }
    }

    keys.sideToMove = generate();

    for (Key& key : keys.castling) {
        key = generate();
    }

    for (Key& key : keys.enPassant) {
        key = generate();
    }

    initialised = true;
}

void init() {
    if (!initialised) {
        generateKeys();
    }
}

Key computeHash(const Position& position) {
    if (!initialised) {
        throw std::logic_error("Zobrist keys have not been initialised");
    }

    Key hash = 0;

    for (int piece = 0; piece < 12; ++piece) {
        Bitboard board = position.pieces[piece];

        while (board) {
            Square square = static_cast<Square>(std::countr_zero(board));

            board &= board - 1;

            hash ^= keys.pieces[piece][square];
        }
    }

    if (position.sideToMove == Colour::Black) {
        hash ^= keys.sideToMove;
    }

    hash ^= keys.castling[position.castlingRights];

    if (position.enPassant != NO_SQUARE) {
        hash ^= keys.enPassant[fileOf(position.enPassant)];
    }

    return hash;
}

Key pieceKey(Colour colour, PieceType piece, Square square) {
    if (!initialised) {
        throw std::logic_error("Zobrist keys not initialised");
    }

    return keys.pieces[pieceIndex(colour, piece)][square];
}

Key sideKey() {
    if (!initialised) {
        throw std::logic_error("Zobrist keys not initialized.");
    }

    return keys.sideToMove;
}

Key castlingKey(uint8_t rights) {
    if (!initialised) {
        throw std::logic_error("Zobrist keys not initialized.");
    }

    return keys.castling[rights];
}

Key enPassantKey(Square square) {
    if (!initialised) {
        throw std::logic_error("Zobrist keys not initialized.");
    }

    if (square == NO_SQUARE) {
        return 0;
    }

    return keys.enPassant[fileOf(square)];
}

} // namespace athena::Zobrist