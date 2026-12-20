#include "evaluation/pst.hpp"

#include "chess/bit.hpp"

namespace athena::Evaluation {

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

static constexpr Square relativeSquare(Colour colour, Square square) {
    return colour == Colour::White ? square : square ^ 56;
}

Score evaluatePieceSquareTables(const Position& position) {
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

} // namespace athena::Evaluation