#include "search.hpp"

#include "chess.hpp"
#include "evaluation.hpp"

namespace athena::Search {

static int evaluateForSideToMove(const Position& position) {
    int score = Evaluation::evaluate(position);

    return position.sideToMove == Colour::White ? score : -score;
}

static int negamax(Position& position, int depth, int ply, int alpha, int beta, uint64_t& nodes) {
    ++nodes;

    MoveList moves;
    generateLegalMoves(position, moves);

    if (moves.size == 0) {
        if (inCheck(position, position.sideToMove)) {
            return -MATE_SCORE + ply;
        }

        return 0;
    }

    if (depth == 0) {
        return evaluateForSideToMove(position);
    }

    int bestScore = -INFINITY_SCORE;

    for (const Move& move : moves) {
        Undo undo = makeMove(position, move);

        int score = -negamax(position, depth - 1, ply + 1, -beta, -alpha, nodes);

        unmakeMove(position, move, undo);

        bestScore = std::max(bestScore, score);
        alpha     = std::max(alpha, score);

        if (alpha >= beta) {
            break;
        }
    }

    return bestScore;
}

SearchResult findBestMove(Position& position, int depth) {
    SearchResult result{};

    if (depth < 1) {
        return result;
    }

    result.depth = depth;

    MoveList moves;
    generateLegalMoves(position, moves);

    if (moves.size == 0) {
        if (inCheck(position, position.sideToMove)) {
            result.score = -MATE_SCORE;
        }

        return result;
    }

    result.hasMove = true;
    result.score   = -INFINITY_SCORE;

    int alpha = -INFINITY_SCORE;
    int beta  =  INFINITY_SCORE;

    for (const Move& move : moves) {
        Undo undo = makeMove(position, move);

        int score = -negamax(position, depth - 1, 1, -beta, -alpha, result.nodes);

        unmakeMove(position, move, undo);

        if (score > result.score) {
            result.score    = score;
            result.bestMove = move;
        }

        alpha = std::max(alpha, score);
    }

    return result;
}

} // namespace athena::Search