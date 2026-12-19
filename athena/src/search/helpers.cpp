#include "search/helpers.hpp"

#include "chess/bit.hpp"
#include "evaluation/evaluation.hpp"

namespace athena::Search {

int evaluateForSideToMove(const Position& position) {
    int score = Evaluation::evaluate(position);

    return position.sideToMove == Colour::White ? score : -score;
}

// Transposition tables
constexpr int MATE_THRESHOLD = MATE_SCORE - MAX_SEARCH_PLY;

int scoreToTT(int score, int ply) {
    if (score >= MATE_THRESHOLD) {
        return score + ply;
    }

    if (score <= -MATE_THRESHOLD) {
        return score - ply;
    }

    return score;
}

int scoreFromTT(int score, int ply) {
    if (score >= MATE_THRESHOLD) {
        return score - ply;
    }

    if (score <= -MATE_THRESHOLD) {
        return score + ply;
    }

    return score;
}

// Move ordering
int pieceValue(PieceType type) {
    return Evaluation::MATERIAL_VALUES[static_cast<int>(type)];
}

static PieceType pieceTypeAt(const Position& position, Square square, Colour side) {
    constexpr PieceType TYPES[] = {
        PieceType::Pawn,
        PieceType::Knight,
        PieceType::Bishop,
        PieceType::Rook,
        PieceType::Queen,
        PieceType::King
    };

    for (PieceType type : TYPES) {
        if (position.getPieces(side, type) & bit(square)) {
            return type;
        }
    }

    return PieceType::None;
}

static int scoreMove(const Position& position, const Move& move, const SearchContext& context, int ply, const Move* ttMove) {
    constexpr int CAPUTRE_BASE   = 100000;
    constexpr int PROMOTION_BASE = 200000;
    constexpr int KILLER_1_SCORE = 90000;
    constexpr int KILLER_2_SCORE = 80000;
    constexpr int TT_MOVE_SCORE  = 1000000;

    if (ttMove && move == *ttMove) {
        return TT_MOVE_SCORE;
    }

    const Colour us    = position.sideToMove;
    const Colour enemy = opposite(us);

    const Square from = move.from();
    const Square to   = move.to();

    const PieceType attacker = pieceTypeAt(position, from, us);

    int score = 0;

    bool isCapture   = position.occupied(to, enemy);
    PieceType victim = PieceType::None;

    if (isCapture) {
        victim = pieceTypeAt(position, to, enemy);
    } else if (attacker == PieceType::Pawn && fileOf(from) != fileOf(to)) {
        isCapture = true;
        victim = PieceType::Pawn;
    }

    if (isCapture) {
        score += CAPUTRE_BASE + pieceValue(victim) * 10 - pieceValue(attacker);
    }

    if (move.isPromotion()) {
        score += PROMOTION_BASE + pieceValue(move.promotion());
    }

    if (!isCapture && !move.isPromotion()) {
        if (ply < MAX_SEARCH_PLY) {
            const auto& killers = context.killers[ply];

            if (killers[0].valid && killers[0].move == move) {
                return KILLER_1_SCORE;
            }

            if (killers[1].valid && killers[1].move == move) {
                return KILLER_2_SCORE;
            }
        }

        score += context.history[static_cast<int>(us)][from][to];
    }

    return score;
}

void orderMoves(const Position& position, MoveList& moves, const SearchContext& context, int ply, const Move* ttMove) {
    std::array<int, 256> scores{};

    for (std::size_t i = 0; i < moves.size; ++i) {
        scores[i] = scoreMove(position, moves[i], context, ply, ttMove);
    }

    for (std::size_t i = 1; i < moves.size; ++i) {
        Move currentMove = moves[i];
        int currentScore = scores[i];

        std::size_t j = i;

        while (j > 0 && scores[j - 1] < currentScore) {
            moves.moves[j] = moves.moves[j - 1];
            scores[j] = scores[j - 1];
            --j;
        }

        moves.moves[j] = currentMove;
        scores[j] = currentScore;
    }
}

} // namespace athena::Search