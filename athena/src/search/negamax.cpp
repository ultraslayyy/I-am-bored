#include "search/negamax.hpp"

#include "chess/bit.hpp"
#include "chess/chess.hpp"
#include "search/helpers.hpp"

namespace athena::Search {

// Quiescence
constexpr int MAX_QUIESCENCE_PLY = 32;

bool isTacticalMove(const Position& position, const Move& move) {
    const Colour us    = position.sideToMove;
    const Colour enemy = opposite(us);

    const Square from = move.from();
    const Square to   = move.to();

    if (move.isPromotion()) {
        return true;
    }

    if (position.occupancy(enemy) & bit(to)) {
        return true;
    }

    if ((position.getPieces(us, PieceType::Pawn) & bit(from)) && fileOf(from) != fileOf(to)) {
        return true;
    }

    return false;
}

static bool quiescence(Position& position, int ply, int qply, int alpha, int beta, SearchContext& context, int& result) {
    context.visitNode(ply);

    if (context.shouldStop()) {
        return false;
    }

    const bool checked = inCheck(position, position.sideToMove);

    if (ply >= MAX_SEARCH_PLY - 1) {
        result = evaluateForSideToMove(position);
        return true;
    }
    
    MoveList moves;
    generateLegalMoves(position, moves);

    if (moves.size == 0) {
        if (checked) {
            result = -MATE_SCORE + ply;
        } else {
            result = 0;
        }

        return true;
    }

    int bestScore = -INFINITY_SCORE;

    if (!checked) {
        const int standPat = evaluateForSideToMove(position);

        if (standPat >= beta) {
            result = standPat;
            return true;
        }

        bestScore = standPat;
        alpha = std::max(alpha, standPat);

        if (qply >= MAX_QUIESCENCE_PLY) {
            result = bestScore;
            return true;
        }
    }

    orderMoves(position, moves, context, ply);

    for (const Move& move : moves) {
        if (!checked && !isTacticalMove(position, move)) {
            continue;
        }

        Undo undo = makeMove(position, move);

        int score = 0;

        bool completed;

        if (qply >= MAX_QUIESCENCE_PLY) {
            score = -evaluateForSideToMove(position);
            completed = true;
        } else {
            completed = quiescence(position, ply + 1, qply + 1, -beta, -alpha, context, score);
            score = -score;
        }

        unmakeMove(position, move, undo);

        if (!completed) {
            return false;
        }

        bestScore = std::max(bestScore, score);
        alpha = std::max(alpha, score);

        if (alpha >= beta) {
            break;
        }
    }

    result = bestScore;
    return true;
}

// Negamax
bool negamax(Position& position, int depth, int ply, int alpha, int beta, SearchContext& context, TranspositionTable& tt, int& result) {
    context.visitNode(ply);

    if (context.shouldStop()) {
        return false;
    }

    if (ply >= MAX_SEARCH_PLY - 1) {
        result = evaluateForSideToMove(position);
        return true;
    }

    context.pvLength[ply] = ply;
    
    if (depth <= 0) {
        return quiescence(position, ply, 0, alpha, beta, context, result);
    }
    
    const int originalAlpha = alpha;

    auto entry = tt.probe(position.hash);

    Move ttMove{};
    bool hasTTMove = false;

    if (entry) {
        if (entry->hasMove) {
            ttMove = entry->bestMove;
            hasTTMove = true;
        }

        if (entry->depth >= depth) {
            const int ttScore = scoreFromTT(entry->score, ply);

            switch (entry->bound) {
                case Bound::Exact:
                    result = ttScore;
                    return true;

                case Bound::LowerBound:
                    if (ttScore >= beta) {
                        result = ttScore;
                        return true;
                    }
                    break;

                case Bound::UpperBound:
                    if (ttScore <= alpha) {
                        result = ttScore;
                        return true;
                    }
                    break;
            }
        }
    }

    MoveList moves;
    generateLegalMoves(position, moves);

    if (moves.size == 0) {
        const int score = inCheck(position, position.sideToMove) ? -MATE_SCORE + ply : 0;

        tt.store(position.hash, depth, scoreToTT(score, ply), Bound::Exact, Move{}, false);

        result = score;
        return true;
    }

    orderMoves(position, moves, context, ply, hasTTMove ? &ttMove : nullptr);

    int bestScore = -INFINITY_SCORE;
    Move bestMove{};
    bool hasBestMove = false;

    bool firstMove = true;

    for (const Move& move : moves) {
        const bool tactical = isTacticalMove(position, move);

        Undo undo = makeMove(position, move);

        int score = 0;
        bool completed = false;

        if (firstMove) {
            completed = negamax(position, depth - 1, ply + 1, -beta, -alpha, context, tt, score);
            score = -score;
        } else {
            completed = negamax(position, depth - 1, ply + 1, -alpha - 1, -alpha, context, tt, score);
            score = -score;

            // Better score, full window search
            if (completed && score > alpha && score < beta) {
                completed = negamax(position, depth - 1, ply + 1, -beta, -alpha, context, tt, score);
                score = -score;
            }
        }

        unmakeMove(position, move, undo);

        if (!completed) {
            return false;
        }

        firstMove = false;

        if (score > bestScore) {
            bestScore   = score;
            bestMove    = move;
            hasBestMove = true;

            context.pv[ply][ply] = move;

            for (int i = ply + 1; i < context.pvLength[ply + 1]; ++i) {
                context.pv[ply][i] = context.pv[ply + 1][i];
            }

            context.pvLength[ply] = context.pvLength[ply + 1];
        }

        alpha = std::max(alpha, score);

        if (alpha >= beta) {
            if (!tactical) {
                storeKillerMove(context, ply, move);
                updateHistory(context, position.sideToMove, move, depth);
            }

            break;
        }
    }

    Bound bound;

    if (bestScore <= originalAlpha) {
        bound = Bound::UpperBound;
    } else if (bestScore >= beta) {
        bound = Bound::LowerBound;
    } else {
        bound = Bound::Exact;
    }

    tt.store(position.hash, depth, scoreToTT(bestScore, ply), bound, bestMove, hasBestMove);

    result = bestScore;
    return true;
}

} // namespace athena::Search