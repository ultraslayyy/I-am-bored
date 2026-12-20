#include "search/negamax.hpp"

#include "chess/bit.hpp"
#include "chess/chess.hpp"
#include "search/helpers.hpp"
#include "search/see.hpp"

namespace athena::Search {

constexpr int MIN_LMR_DEPTH      = 3;
constexpr int MIN_LMR_MOVE_INDEX = 3;

constexpr int MIN_NMP_DEPTH          = 3;
constexpr int NMP_BASE_REDUCTION     = 2;
constexpr int NMP_VERIFICATION_DEPTH = 6;

// Quiescence
constexpr int MAX_QUIESCENCE_PLY       =  32;
constexpr int QUIESCENCE_SEE_THRESHOLD = -100;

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

        const bool isCapture = !move.isPromotion() && isTacticalMove(position, move);

        const int seeScore = (!checked && isCapture) ? staticExchangeEvaluation(position, move) : 0;

        Undo undo = makeMove(position, move);

        const bool givesCheck = inCheck(position, position.sideToMove);

        if (!checked && isCapture && seeScore < QUIESCENCE_SEE_THRESHOLD && !givesCheck) {
            unmakeMove(position, move, undo);
            continue;
        }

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
        alpha     = std::max(alpha,     score);

        if (alpha >= beta) {
            break;
        }
    }

    result = bestScore;
    return true;
}

// LMR (Late Move Reductions)
static int calculateReduction(int depth, int moveIndex, int historyScore, bool pvNode, bool improving) {
    if (depth < MIN_LMR_DEPTH || moveIndex < MIN_LMR_MOVE_INDEX) {
        return 0;
    }

    const double baseReduction = 0.75 + (std::log(static_cast<double>(depth)) * std::log(static_cast<double>(moveIndex))) / 2.0;

    int reduction = static_cast<int>(baseReduction);

    constexpr int HISTORY_THRESHOLD = 2048;

    if (pvNode) {
        --reduction;
    }

    if (improving) {
        --reduction;
    }

    if (historyScore > HISTORY_THRESHOLD) {
        --reduction;
    } else if (historyScore < -HISTORY_THRESHOLD) {
        ++reduction;
    }

    return std::clamp(reduction, 0, depth - 2);
}

static bool isKillerMove(const SearchContext& context, int ply, const Move& move) {
    for (const KillerMove& killer : context.killers[ply]) {
        if (killer.valid && killer.move == move) {
            return true;
        }
    }

    return false;
}

// NMP (Null Move Pruning)
static bool hasNonPawnMaterial(const Position& position, Colour colour) {
    const Bitboard nonPawnPieces = position.occupancy(colour) & ~(position.getPieces(colour, PieceType::Pawn) | position.getPieces(colour, PieceType::King));
    return nonPawnPieces != EMPTY;
}

// Negamax
bool negamax(Position& position, int depth, int ply, int alpha, int beta, SearchContext& context, TranspositionTable& tt, int& result, bool allowNullMove) {
    context.visitNode(ply);

    if (context.shouldStop()) {
        return false;
    }

    if (ply >= MAX_SEARCH_PLY - 1) {
        result = evaluateForSideToMove(position);
        return true;
    }

    context.staticEvalValid[ply] = false;

    context.pvLength[ply] = ply;
    
    if (depth <= 0) {
        return quiescence(position, ply, 0, alpha, beta, context, result);
    }
    
    const int originalAlpha = alpha;

    const bool pvNode = beta - alpha > 1;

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

    const bool nodeInCheck = inCheck(position, position.sideToMove);

    int staticScore = 0;
    bool improving = false;

    if (!nodeInCheck) {
        staticScore = evaluateForSideToMove(position);

        if (ply >= 2 && context.staticEvalValid[ply - 2]) {
            improving = staticScore > context.staticEval[ply - 2];
        }

        context.staticEval[ply] = staticScore;
        context.staticEvalValid[ply] = true;
    }

    if (allowNullMove && !nodeInCheck && depth >= MIN_NMP_DEPTH && beta < MATE_SCORE - MAX_SEARCH_PLY && hasNonPawnMaterial(position, position.sideToMove)) {
        const int reduction = NMP_BASE_REDUCTION + depth / 4;

        Undo undo = makeNullMove(position);

        int nullScore = 0;

        const bool completed = negamax(position, depth - 1 - reduction, ply + 1, -beta, -beta + 1, context, tt, nullScore, false);
        nullScore = -nullScore;

        unmakeNullMove(position, undo);

        if (!completed) {
            return false;
        }

        if (nullScore >= beta) {
            if (depth >= NMP_VERIFICATION_DEPTH) {
                int verificationScore = 0;

                const bool verified = negamax(position, depth - reduction, ply, beta - 1, beta, context, tt, verificationScore, false);
                if (!verified) {
                    return false;
                }

                if (verificationScore >= beta) {
                    result = verificationScore;
                    return true;
                }
            } else {
                result = nullScore;
                return true;
            }
        }
    }

    orderMoves(position, moves, context, ply, hasTTMove ? &ttMove : nullptr);

    int bestScore = -INFINITY_SCORE;
    Move bestMove{};
    bool hasBestMove = false;

    bool firstMove = true;

    std::array<Move, 256> searchedQuietMoves{};
    std::size_t searchedQuietCount = 0;

    for (std::size_t moveIndex = 0; moveIndex < moves.size; ++moveIndex) {
        const Move& move = moves[moveIndex];

        const bool tactical = isTacticalMove(position, move);
        const bool isTTMove = hasTTMove && move == ttMove;

        const bool killerMove = isKillerMove(context, ply, move);

        // LMR eligibility
        const bool canReduce = !firstMove && !nodeInCheck && depth >= MIN_LMR_DEPTH && moveIndex >= MIN_LMR_MOVE_INDEX && !tactical && !isTTMove && !killerMove;

        const int historyScore = context.history[static_cast<int>(position.sideToMove)][move.from()][move.to()];
        const int reduction = canReduce ? calculateReduction(depth, static_cast<int>(moveIndex), historyScore, pvNode, improving) : 0;

        Undo undo = makeMove(position, move);

        const bool givesCheck = reduction > 0 && inCheck(position, position.sideToMove);

        const int fullDepth    = depth - 1;
        const int reducedDepth = givesCheck ? fullDepth : fullDepth - reduction;

        int score = 0;
        bool completed = false;

        if (firstMove) {
            completed = negamax(position, fullDepth, ply + 1, -beta, -alpha, context, tt, score);
            score = -score;
        } else {
            completed = negamax(position, reducedDepth, ply + 1, -alpha - 1, -alpha, context, tt, score);
            score = -score;

            if (completed && reducedDepth < fullDepth && score > alpha) {
                completed = negamax(position, fullDepth, ply + 1, -alpha - 1, -alpha, context, tt, score);
                score = -score;
            }

            if (completed && score > alpha && score < beta) {
                completed = negamax(position, fullDepth, ply + 1, -beta, -alpha, context, tt, score);
                score = -score;
            }
        }

        unmakeMove(position, move, undo);

        if (!completed) {
            return false;
        }

        if (!tactical) {
            searchedQuietMoves[searchedQuietCount++] = move;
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
                updateHistory(context, position.sideToMove, move, depth, true);

                for (std::size_t i = 0; i + 1 < searchedQuietCount; ++i) {
                    updateHistory(context, position.sideToMove, searchedQuietMoves[i], depth, false);
                }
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