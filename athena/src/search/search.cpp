#include "search/search.hpp"

#include "chess/bit.hpp"
#include "chess/chess.hpp"
#include "search/negamax.hpp"
#include "search/helpers.hpp"
#include "tt/transposition_table.hpp"

#include <algorithm>
#include <atomic>
#include <bit>
#include <memory>
#include <optional>
#include <thread>

/**
 * @todo
 * - Reverse Futility Pruning
 * - Futility Pruning
 * - Late Move Pruning
 */

namespace athena::Search {

using Clock = std::chrono::steady_clock;

struct SearchTimeBudget {
    std::optional<Clock::time_point> softDeadline;
    std::optional<Clock::time_point> hardDeadline;
};

// UCI ponderhit
void ponderHit(const std::shared_ptr<SearchControl>& control) {
    if (!control) {
        return;
    }

    control->ponderHit.store(true, std::memory_order_release);
}

// Time helpers

static double calculateComplexity(Position& position, const MoveList& moves) {
    const Colour us    = position.sideToMove;
    const Colour enemy = opposite(us);

    double complexity = 0.0;

    complexity += std::min(1.0, static_cast<double>(moves.size) / 40.0) * 0.10;

    int captures   = 0;
    int promotions = 0;
    int checks     = 0;

    for (const Move& move : moves) {
        if (isTacticalMove(position, move) && !move.isPromotion()) {
            ++captures;
        }

        if (move.isPromotion()) {
            ++promotions;
        }

        Undo undo = makeMove(position, move);
        if (inCheck(position, enemy)) {
            ++checks;
        }
        unmakeMove(position, move, undo);
    }

    complexity += std::min(1.0, static_cast<double>(captures)   / 8.0) * 0.20;
    complexity += std::min(1.0, static_cast<double>(promotions) / 2.0) * 0.15;
    complexity += std::min(1.0, static_cast<double>(checks)     / 6.0) * 0.20;

    if (inCheck(position, us)) {
        complexity += 0.25;
    }

    int materialUs    = 0;
    int materialEnemy = 0;

    for (int type = 0; type < 5; ++type) {
        const auto pieceType = static_cast<PieceType>(type);

        materialUs    += std::popcount(position.getPieces(us,    pieceType)) * pieceValue(pieceType);
        materialEnemy += std::popcount(position.getPieces(enemy, pieceType)) * pieceValue(pieceType);
    }

    const int imbalance = std::abs(materialUs - materialEnemy);

    complexity += std::min(1.0, static_cast<double>(imbalance) / 1500.0) * 0.15;

    return std::clamp(complexity, 0.0, 1.0);
}

static SearchTimeBudget calculateTimeBudget(const Position& position, const SearchLimits& limits, double complexity) {
    SearchTimeBudget budget{};

    if (limits.infinite || limits.ponder) {
        return budget;
    }

    const auto now = Clock::now();

    if (limits.moveTime > 0) {
        const int usable   = std::max(1, limits.moveTime - std::min(30, limits.moveTime / 10));
        const int softTime = std::max(1, usable * 7 / 10);

        budget.softDeadline = now + std::chrono::milliseconds(softTime);
        budget.hardDeadline = now + std::chrono::milliseconds(usable);

        return budget;
    }

    const bool white = position.sideToMove == Colour::White;

    const int remaining = white ? limits.whiteTime      : limits.blackTime;
    const int increment = white ? limits.whiteIncrement : limits.blackIncrement;

    if (remaining < 0) {
        return budget;
    }

    const int reserve = std::max(50, remaining / 50);

    const int usable = std::max(1, remaining - reserve - limits.moveOverhead);

    const int expectedMoves = limits.movesToGo > 0 ? limits.movesToGo : 40;

    const int baseTime = usable * 7 / (10 * expectedMoves);

    const int incrementTime = std::min(increment * 4 / 5, usable / 10);

    const double complexityFactor = 0.65 + complexity * 0.85;

    const int targetTime = std::max(1, static_cast<int>((baseTime + incrementTime) * complexityFactor));

    const int hardTime = std::min(usable, std::max(targetTime, targetTime * 3 / 2));
    const int softTime = targetTime;

    budget.softDeadline = now + std::chrono::milliseconds(softTime);
    budget.hardDeadline = now + std::chrono::milliseconds(hardTime);

    return budget;
}

// for tuning: try 15, 25, 50, and 100
constexpr int ASPIRATION_WINDOW = 25;
constexpr int MAX_ASPIRATION_WINDOW = INFINITY_SCORE;

static void helperSearch(Position position, const SearchLimits& limits, TranspositionTable& tt, const std::shared_ptr<SharedSearchState>& shared, std::stop_token stopToken, MoveList moves, const SearchTimeBudget& timeBudget) {
    SearchContext context{};

    context.stopToken = stopToken;
    context.shared    = shared;
    context.softDeadline = timeBudget.softDeadline;
    context.hardDeadline = timeBudget.hardDeadline;
    context.control   = limits.control;

    Move ttMove{};
    bool hasTTMove = false;

    if (auto entry = tt.probe(position.hash); entry && entry->hasMove) {
        ttMove = entry->bestMove;
        hasTTMove = true;
    }

    orderMoves(position, moves, context, 0, hasTTMove ? &ttMove : nullptr);

    const int maxDepth = std::clamp(limits.depth, 1, MAX_SEARCH_PLY - 2);

    int previousScore = evaluateForSideToMove(position);

    for (int depth = 1; depth <= maxDepth; ++depth) {
        if (context.shouldStop()) {
            break;
        }

        int delta = ASPIRATION_WINDOW;

        int alpha = -INFINITY_SCORE;
        int beta  =  INFINITY_SCORE;

        if (depth > 1) {
            alpha = std::max(-INFINITY_SCORE, previousScore - delta);
            beta  = std::min( INFINITY_SCORE, previousScore + delta);
        }

        bool iterationCompleted = false;

        Move bestMove{};
        bool hasBestMove = false;
        int  bestScore   = -INFINITY_SCORE;

        while (!iterationCompleted) {
            context.pvLength.fill(0);

            bestScore = -INFINITY_SCORE;
            hasBestMove = false;

            bool completedSearch = true;
            int  searchAlpha = alpha;

            for (std::size_t i = 0; i < moves.size; ++i) {
                if (context.shouldStop()) {
                    completedSearch = false;
                    break;
                }

                const Move move = moves[i];

                Undo undo = makeMove(position, move);

                int score = 0;
                bool completed = false;

                if (i == 0) {
                    completed = negamax(position, depth - 1, 1, -beta, -searchAlpha, context, tt, score);
                    score = -score;
                } else {
                    completed = negamax(position, depth - 1, 1, -searchAlpha - 1, -searchAlpha, context, tt, score);
                    score = -score;

                    if (completed && score > searchAlpha && score < beta) {
                        completed = negamax(position, depth - 1, 1, -beta, -searchAlpha, context, tt, score);
                        score = -score;
                    }
                }

                unmakeMove(position, move, undo);

                if (!completed) {
                    completedSearch = false;
                    break;
                }

                if (score > bestScore) {
                    bestScore   = score;
                    bestMove    = move;
                    hasBestMove = true;
                }

                searchAlpha = std::max(searchAlpha, score);

                if (searchAlpha >= beta) {
                    break;
                }
            }

            if (!completedSearch || !hasBestMove) {
                break;
            }

            if (bestScore <= alpha) {
                alpha = std::max(-INFINITY_SCORE, alpha - delta);
                delta = std::min(MAX_ASPIRATION_WINDOW, delta * 2);
                continue;
            }

            if (bestScore >= beta) {
                beta  = std::min(INFINITY_SCORE, beta + delta);
                delta = std::min(MAX_ASPIRATION_WINDOW, delta * 2);
                continue;
            }

            iterationCompleted = true;
        }

        if (!iterationCompleted) {
            break;
        }

        previousScore = bestScore;

        tt.store(position.hash, depth, scoreToTT(bestScore, 0), Bound::Exact, bestMove, true);

        orderMoves(position, moves, context, 0, &bestMove);

        if (context.softDeadline && Clock::now() >= *context.softDeadline) {
            break;
        }
    }
}

// Find best move
SearchResult findBestMove(Position& position, const SearchLimits& limits, TranspositionTable& tt, std::stop_token stopToken, InfoCallback onInfo, const Opening::PolyglotBook* book, std::mt19937_64* bookRng, int gamePly, int bookDepth) {
    SearchResult result{};

    auto shared = std::make_shared<SharedSearchState>();
    shared->nodeLimit = limits.nodes;

    SearchContext context{};

    context.stopToken    = stopToken;
    context.shared       = shared;
    context.control      = limits.control;

    const auto start = Clock::now();

    MoveList moves;
    generateLegalMoves(position, moves);

    if (!limits.searchMoves.empty()) {
        MoveList filtered;

        for (const Move& move : moves) {
            for (const Move& allowed : limits.searchMoves) {
                if (move == allowed) {
                    filtered.push(move);
                    break;
                }
            }
        }

        moves = std::move(filtered);
    }

    if (moves.size == 0) {
        if (inCheck(position, position.sideToMove)) {
            result.score = -MATE_SCORE;
        }

        tt.store(position.hash, 0, scoreToTT(result.score, 0), Bound::Exact, Move{}, false);

        return result;
    }

    if (book && bookRng && bookDepth > 0 && gamePly < bookDepth && !limits.infinite && !limits.ponder && !stopToken.stop_requested()) {
        const uint64_t key = Opening::polyglotHash(position);

        if (auto bookMove = book->probe(key, moves, *bookRng)) {
            result.bestMove = *bookMove;
            result.hasMove  =  true;
            result.score    =  evaluateForSideToMove(position);
            result.depth    =  0;
            result.nodes    =  0;

            return result;
        }
    }

    const double complexity = calculateComplexity(position, moves);
    const SearchTimeBudget timeBudget = calculateTimeBudget(position, limits, complexity);

    context.softDeadline = timeBudget.softDeadline;
    context.hardDeadline = timeBudget.hardDeadline;
    result.bestMove = moves[0];
    result.hasMove  = true;
    result.score    = evaluateForSideToMove(position);

    auto entry = tt.probe(position.hash);

    Move ttMove{};
    bool hasTTMove = false;

    if (entry && entry->hasMove) {
        ttMove = entry->bestMove;
        hasTTMove = true;
    }

    orderMoves(position, moves, context, 0, hasTTMove ? &ttMove : nullptr);

    // Lazy SMP
    std::vector<std::jthread> workers;
    const int threadCount = std::clamp(limits.threads, 1, 64);
    workers.reserve(threadCount - 1);
    for (int i = 1; i < threadCount; ++i) {
        workers.emplace_back([position, limits, &tt, shared, moves, timeBudget](std::stop_token workerStopToken) mutable {
            helperSearch(position, limits, tt, shared, workerStopToken, std::move(moves), timeBudget);
        });
    }

    const int maxDepth = std::clamp(limits.depth, 1, MAX_SEARCH_PLY - 2);

    for (int depth = 1; depth <= maxDepth; ++depth) {
        if (context.shouldStop()) {
            break;
        }

        int delta = ASPIRATION_WINDOW;

        int alpha = -INFINITY_SCORE;
        int beta  =  INFINITY_SCORE;

        if (depth > 1) {
            alpha = std::max(-INFINITY_SCORE, result.score - delta);
            beta  = std::min( INFINITY_SCORE, result.score + delta);
        }

        bool iterationCompleted = false;

        Move iterationBestMove{};
        int iterationBestScore = -INFINITY_SCORE;

        while (!iterationCompleted) {
            context.pvLength.fill(0);
            context.selectiveDepth = 0;

            iterationBestScore    = -INFINITY_SCORE;
            bool iterationHasMove = false;
            bool completedSearch  = true;

            int searchAlpha = alpha;

            for (std::size_t moveIndex = 0; moveIndex < moves.size; ++moveIndex) {
                if (context.shouldStop()) {
                    completedSearch = false;
                    break;
                }

                const Move& move = moves[moveIndex];

                if (onInfo) {
                    SearchInfo info{};

                    info.depth = depth;
                    info.selectiveDepth = context.selectiveDepth;

                    const uint64_t totalNodes = shared->nodes.load(std::memory_order_relaxed);
                    info.nodes   = totalNodes;

                    info.time = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();

                    info.nodesPerSecond = totalNodes * 1000 / static_cast<uint64_t>(std::max<uint64_t>(1, info.time));

                    info.currentMove = move;
                    info.currentMoveNumber = static_cast<int>(moveIndex + 1);

                    info.hasCurrentMove = true;

                    onInfo(info);
                }

                Undo undo = makeMove(position, move);

                int score = 0;
                bool completed = false;

                if (moveIndex == 0) {
                    completed = negamax(position, depth - 1, 1, -beta, -searchAlpha, context, tt, score);
                    score = -score;
                } else {
                    completed = negamax(position, depth - 1, 1, -searchAlpha - 1, -searchAlpha, context, tt, score);
                    score = -score;

                    if (completed && score > searchAlpha && score < beta) {
                        completed = negamax(position, depth - 1, 1, -beta, -searchAlpha, context, tt, score);
                        score = -score;
                    }
                }

                unmakeMove(position, move, undo);

                if (!completed) {
                    completedSearch = false;
                    break;
                }

                if (score > iterationBestScore) {
                    iterationBestScore = score;
                    iterationBestMove  = move;
                    iterationHasMove   = true;

                    context.pv[0][0] = move;

                    for (int i = 1; i < context.pvLength[1]; ++i) {
                        context.pv[0][i] = context.pv[1][i];
                    }

                    context.pvLength[0] = context.pvLength[1];
                }

                searchAlpha = std::max(searchAlpha, score);

                if (searchAlpha >= beta) {
                    break;
                }
            }

            if (!completedSearch || !iterationHasMove) {
                iterationCompleted = false;
                break;
            }

            if (iterationBestScore <= alpha) {
                alpha = std::max(-INFINITY_SCORE, alpha - delta);
                delta = std::min(MAX_ASPIRATION_WINDOW, delta * 2);
                continue;
            }

            if (iterationBestScore >= beta) {
                beta  = std::min(INFINITY_SCORE, beta + delta);
                delta = std::min(MAX_ASPIRATION_WINDOW, delta * 2);
                continue;
            }

            iterationCompleted = true;
        }

        if (!iterationCompleted) {
            break;
        }

        result.bestMove = iterationBestMove;
        result.score    = iterationBestScore;
        result.depth    = depth;
        result.hasMove  = true;

        result.nodes = shared->nodes.load(std::memory_order_relaxed);

        tt.store(position.hash, depth, scoreToTT(result.score, 0), Bound::Exact, result.bestMove, true);

        Move pvMove = result.bestMove;
        orderMoves(position, moves, context, 0, &pvMove);

        if (onInfo) {
            SearchInfo info{};

            info.depth = depth;
            info.selectiveDepth = context.selectiveDepth;
            info.score = result.score;

            const uint64_t totalNodes = shared->nodes.load(std::memory_order_relaxed);

            info.nodes = totalNodes;

            info.time = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();

            info.nodesPerSecond = totalNodes * 1000 / static_cast<uint64_t>(std::max<uint64_t>(1, info.time));

            info.hashfull = static_cast<int>(tt.hashfull());

            for (int i = 0; i < context.pvLength[0]; ++i) {
                info.principalVariation.push_back(context.pv[0][i]);
            }

            onInfo(info);
        }

        if (context.softDeadline &&
            Clock::now() >= *context.softDeadline) {
            break;
        }
    }

    result.nodes = shared->nodes.load(std::memory_order_relaxed);

    shared->stopped.store(true, std::memory_order_release);

    for (auto& worker : workers) {
        worker.request_stop();
    }

    workers.clear();

    return result;
}

} // namespace athena::Search