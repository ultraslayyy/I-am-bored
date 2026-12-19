#include "evaluation/mobility.hpp"

#include "chess/attacks.hpp"

namespace athena::Evaluation {

constexpr int MOBILITY_WEIGHTS[6] = {
    0, // Pawn
    4, // Knight
    3, // Bishop
    2, // Rook
    1, // Queen
    0  // King
};

Score evaluateMobility(const Position& position) {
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

} // namespace athena::Evaluation