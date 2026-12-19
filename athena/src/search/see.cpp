#include "search/see.hpp"

#include "chess/attacks.hpp"
#include "chess/bit.hpp"
#include "evaluation/evaluation.hpp"

namespace athena::Search {

namespace {

constexpr int seePieceValue(PieceType type) {
    return Evaluation::MATERIAL_VALUES[static_cast<int>(type)];
}

struct ExchangeState {
    std::array<Bitboard, 12> pieces{};
    Bitboard occupied = EMPTY;
};

void removePiece(ExchangeState& state, Colour colour, PieceType type, Square square) {
    state.pieces[pieceIndex(colour, type)] &= ~bit(square);
    state.occupied &= ~bit(square);
}

void addPiece(ExchangeState& state, Colour colour, PieceType type, Square square) {
    state.pieces[pieceIndex(colour, type)] |= bit(square);
    state.occupied |= bit(square);
}

Bitboard attackersTo(const ExchangeState& state, Square target, Colour colour) {
    const auto pieces = [&](PieceType type) {
        return state.pieces[pieceIndex(colour, type)];
    };

    Bitboard attackers = EMPTY;

    attackers |= pieces(PieceType::Pawn)   & Attacks::pawn(opposite(colour), target);
    attackers |= pieces(PieceType::Knight) & Attacks::knight(target);
    attackers |= pieces(PieceType::Bishop) & Attacks::bishop(target, state.occupied);
    attackers |= pieces(PieceType::Rook)   & Attacks::rook  (target, state.occupied);
    attackers |= pieces(PieceType::Queen)  & Attacks::queen (target, state.occupied);
    attackers |= pieces(PieceType::King)   & Attacks::king  (target);

    return attackers;
}

bool leastValuableAttacker(const ExchangeState& state, Square target, Colour colour, Square& attackerSquare, PieceType& attackerType) {
    const Bitboard attackers = attackersTo(state, target, colour);

    constexpr std::array<PieceType, PIECE_TYPES> ORDER = {
        PieceType::Pawn,
        PieceType::Knight,
        PieceType::Bishop,
        PieceType::Rook,
        PieceType::Queen,
        PieceType::King
    };

    for (PieceType type : ORDER) {
        Bitboard candidates = attackers & state.pieces[pieceIndex(colour, type)];

        if (candidates == EMPTY) {
            continue;
        }

        for (Square square = 0; square < 64; ++square) {
            if (candidates & bit(square)) {
                attackerSquare = square;
                attackerType = type;
                return true;
            }
        }
    }

    return false;
}

bool kingCaptureIsSafe(const ExchangeState& state, Square target, Colour kingColour, Square kingSquare) {
    ExchangeState afterCapture = state;

    for (int type = 0; type < PIECE_TYPES; ++type) {
        afterCapture.pieces[pieceIndex(opposite(kingColour), static_cast<PieceType>(type))] &= ~bit(target);
    }

    afterCapture.occupied &= ~bit(target);

    removePiece(afterCapture, kingColour, PieceType::King, kingSquare);
    addPiece   (afterCapture, kingColour, PieceType::King, target);

    return attackersTo(afterCapture, target, opposite(kingColour)) == EMPTY;
}

} // namespace <anonymous>

int staticExchangeEvaluation(const Position& position, const Move& move) {
    const Square from = move.from();
    const Square target = move.to();

    const Colour us = position.sideToMove;
    const Colour them = opposite(us);

    Piece movingPiece{};

    if (!position.pieceAt(from, movingPiece)) {
        return 0;
    }

    const PieceType movingType = movingPiece.type;

    Square capturedSquare = target;
    Piece captured{};
    bool isCapture = position.pieceAt(target, captured);

    if (movingType == PieceType::Pawn && target == position.enPassant && !isCapture && fileOf(from) != fileOf(target)) {
        capturedSquare = static_cast<Square>(static_cast<int>(target) + (us == Colour::White ? -8 : 8));
        isCapture = position.pieceAt(capturedSquare, captured);
    }

    const PieceType placedType = move.isPromotion() ? move.promotion() : movingType;

    const int promotionGain = move.isPromotion() ? seePieceValue(placedType) - seePieceValue(PieceType::Pawn) : 0;

    if (!isCapture && !move.isPromotion()) {
        return 0;
    }

    ExchangeState state{};
    state.pieces = position.pieces;
    state.occupied = position.occupancy();

    if (isCapture) {
        removePiece(state, them, captured.type, capturedSquare);
    }

    removePiece(state, us, movingType, from);
    addPiece   (state, us, placedType, target);

    std::array<int, 32> gain{};

    gain[0] = (isCapture ? seePieceValue(captured.type) : 0) + promotionGain;

    PieceType occupantType = placedType;
    Colour side = them;

    int depth = 0;

    while (depth < static_cast<int>(gain.size()) - 1) {
        if (occupantType == PieceType::King) {
            break;
        }

        Square attackerSquare = NO_SQUARE;
        PieceType attackerType = PieceType::None;

        if (!leastValuableAttacker(state, target, side, attackerSquare, attackerType)) {
            break;
        }

        if (attackerType == PieceType::King && !kingCaptureIsSafe(state, target, side, attackerSquare)) {
            break;
        }

        ++depth;

        int nextPromotionGain = 0;

        PieceType nextOccupantType = attackerType;

        if (attackerType == PieceType::Pawn && rankOf(target) == (side == Colour::White ? 7 : 0)) {
            nextOccupantType = PieceType::Queen;
            nextPromotionGain = seePieceValue(PieceType::Queen) - seePieceValue(PieceType::Pawn);
        }

        gain[depth] = seePieceValue(occupantType) - gain[depth - 1] + nextPromotionGain;

        removePiece(state, opposite(side), occupantType, target);
        removePiece(state, side, attackerType, attackerSquare);

        addPiece(state, side, nextOccupantType, target);

        occupantType = nextOccupantType;
        side = opposite(side);
    }

    while (depth > 0) {
        gain[depth - 1] = -std::max(-gain[depth - 1], gain[depth]);
        --depth;
    }

    return gain[0];
}

} // namespace athena::Search