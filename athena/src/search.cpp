#include "search.hpp"

#include "chess.hpp"
#include "evaluation.hpp"
#include "transposition_table.hpp"

#include <algorithm>
#include <atomic>
#include <memory>
#include <optional>
#include <thread>


#include <iostream>

/**
 * @todo
 * - If in check only go through moves starting from initial moves that stop check
 */

namespace athena::Search {

namespace {

struct SharedSearchState {
    std::atomic<bool>     stopped{false};
    std::atomic<uint64_t> nodes{0};

    uint64_t nodeLimit = 0;
};

} // namespace

// Killer moves and history heuristics
constexpr int MAX_SEARCH_PLY   = 128;
constexpr int MAX_KILLER_MOVES = 2;

constexpr int MAX_HISTORY_SCORE = 16384;

struct KillerMove {
    Move move{};
    bool valid = false;
};

using Clock = std::chrono::steady_clock;

struct SearchTimeBudget {
    std::optional<Clock::time_point> softDeadline;
    std::optional<Clock::time_point> hardDeadline;
};

struct SearchContext {
    std::array<std::array<KillerMove, MAX_KILLER_MOVES>, MAX_SEARCH_PLY> killers{};

    std::array<std::array<std::array<int, 64>, 64>, 2> history{};

    // Principal variation
    std::array<std::array<Move, MAX_SEARCH_PLY>, MAX_SEARCH_PLY> pv{};

    std::array<int, MAX_SEARCH_PLY> pvLength{};

    uint64_t nodes = 0;

    int selectiveDepth = 0;

    std::stop_token stopToken{};

    std::optional<Clock::time_point> softDeadline;
    std::optional<Clock::time_point> hardDeadline;

    std::shared_ptr<SearchControl> control;

    bool stopped = false;

    std::shared_ptr<SharedSearchState> shared;

    bool shouldStop() {
        if (stopped) {
            return true;
        }

        if (shared && shared->stopped.load(std::memory_order_acquire)) {
            stopped = true;
            return true;
        }

        if (stopToken.stop_requested()) {
            stopped = true;

            if (shared) {
                shared->stopped.store(true, std::memory_order_release);
            }

            return true;
        }

        if (shared && shared->nodeLimit != 0) {
            if (shared->nodes.load(std::memory_order_relaxed) >= shared->nodeLimit) {
                stopped = true;
                shared->stopped.store(true, std::memory_order_release);
                return true;
            }
        }

        if ((nodes & 63) == 0) {
            if (hardDeadline && Clock::now() >= *hardDeadline) {
                stopped = true;

                if (shared) {
                    shared->stopped.store(true, std::memory_order_release);
                }

                return true;
            }

            if (control) {
                const int64_t deadlineNs = control->deadlineNs.load(std::memory_order_acquire);
                if (deadlineNs != 0) {
                    const auto now   = Clock::now();
                    const auto nowNs = std::chrono::duration_cast<std::chrono::nanoseconds>(now.time_since_epoch()).count();
                    
                    if (nowNs >= deadlineNs) {
                        stopped = true;

                        if (shared) {
                            shared->stopped.store(true, std::memory_order_release);
                        }

                        return true;
                    }
                }
            }
        }

        return false;
    }

    void visitNode(int ply) {
        ++nodes;
        
        if (shared) {
            shared->nodes.fetch_add(1, std::memory_order_relaxed);
        }

        selectiveDepth = std::max(selectiveDepth, ply);
    }
};

static void storeKillerMove(SearchContext& context, int ply, const Move& move) {
    if (ply >= MAX_SEARCH_PLY) {
        return;
    }

    auto& killers = context.killers[ply];

    if (killers[0].valid && killers[0].move == move) {
        return;
    }

    killers[1] = killers[0];
    killers[0] = {move, true};
}

static void updateHistory(SearchContext& context, Colour side, const Move& move, int depth) {
    int& score = context.history[static_cast<int>(side)][move.from()][move.to()];

    const int bonus = std::min(depth * depth, MAX_HISTORY_SCORE);

    score += bonus - score * bonus / MAX_HISTORY_SCORE;

    score = std::clamp(score, -MAX_HISTORY_SCORE, MAX_HISTORY_SCORE);
}

// UCI ponderhit
void ponderHit(const std::shared_ptr<SearchControl>& control) {
    if (!control) {
        return;
    }

    control->ponderHit.store(true, std::memory_order_release);
}

// Transposition tables
constexpr int MATE_THRESHOLD = MATE_SCORE - MAX_SEARCH_PLY;

static int scoreToTT(int score, int ply) {
    if (score >= MATE_THRESHOLD)
        return score + ply;

    if (score <= -MATE_THRESHOLD)
        return score - ply;

    return score;
}

static int scoreFromTT(int score, int ply) {
    if (score >= MATE_THRESHOLD)
        return score - ply;

    if (score <= -MATE_THRESHOLD)
        return score + ply;

    return score;
}

// Move ordering
static int pieceValue(PieceType type) {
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

static void orderMoves(const Position& position, MoveList& moves, const SearchContext& context, int ply, const Move* ttMove = nullptr) {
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

static int evaluateForSideToMove(const Position& position) {
    int score = Evaluation::evaluate(position);

    return position.sideToMove == Colour::White ? score : -score;
}

// Quiescence
constexpr int MAX_QUIESCENCE_PLY = 32;

static bool isTacticalMove(const Position& position, const Move& move) {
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
static bool negamax(Position& position, int depth, int ply, int alpha, int beta, SearchContext& context, TranspositionTable& tt, int& result) {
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

    for (const Move& move : moves) {
        const bool tactical = isTacticalMove(position, move);

        Undo undo = makeMove(position, move);

        int score = 0;

        bool completed = -negamax(position, depth - 1, ply + 1, -beta, -alpha, context, tt, score);
        score = -score;

        unmakeMove(position, move, undo);

        if (!completed) {
            return false;
        }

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

    auto msUntil = [](const auto& deadline) -> int64_t {
        if (!deadline) return -1;
        return std::chrono::duration_cast<std::chrono::milliseconds>(*deadline - Clock::now()).count();
    };

    std::cerr
        << "[TIME] Remaining: " << remaining << "ms\n"
        << "[TIME] Increment: " << increment << "ms\n"
        << "[TIME] Complexity: " << complexity << '\n'
        << "[TIME] Soft: " << msUntil(budget.softDeadline) << "ms\n"
        << "[TIME] Hard: " << msUntil(budget.hardDeadline) << "ms\n";

    return budget;
}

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

    for (int depth = 1; depth <= maxDepth; ++depth) {
        if (context.shouldStop()) {
            break;
        }

        context.pvLength.fill(0);

        int alpha      = -INFINITY_SCORE;
        const int beta =  INFINITY_SCORE;

        int bestScore = -INFINITY_SCORE;

        Move bestMove{};
        bool hasBestMove = false;

        bool completedIteration = true;

        for (std::size_t i = 0; i < moves.size; ++i) {
            if (context.shouldStop()) {
                completedIteration = false;
                break;
            }

            const Move move = moves[i];

            Undo undo = makeMove(position, move);

            int score = 0;

            bool completed = negamax(position, depth - 1, 1, -beta, -alpha, context, tt, score);
            score = -score;

            unmakeMove(position, move, undo);

            if (!completed) {
                completedIteration = false;
                break;
            }

            if (score > bestScore) {
                bestScore = score;
                bestMove  = move;
                hasBestMove = true;
            }

            alpha = std::max(alpha, score);
        }

        if (!completedIteration || !hasBestMove) {
            break;
        }

        tt.store(position.hash, depth, scoreToTT(bestScore, 0), Bound::Exact, bestMove, true);

        orderMoves(position, moves, context, 0, &bestMove);

        if (context.softDeadline && Clock::now() >= *context.softDeadline) {
            break;
        }
    }
}

// Find best move
SearchResult findBestMove(Position& position, const SearchLimits& limits, TranspositionTable& tt, std::stop_token stopToken, InfoCallback onInfo) {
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
        context.pvLength.fill(0);

        context.selectiveDepth = 0;

        if (context.shouldStop()) {
            break;
        }

        int alpha = -INFINITY_SCORE;
        const int beta = INFINITY_SCORE;

        int iterationBestScore = -INFINITY_SCORE;

        Move iterationBestMove{};
        bool iterationHasMove = false;

        bool completedIteration = true;

        for (std::size_t moveIndex = 0; moveIndex < moves.size; ++moveIndex) {
            const Move& move = moves[moveIndex];

            if (context.shouldStop()) {
                completedIteration = false;
                break;
            }

            if (onInfo) {
                SearchInfo info{};

                info.depth = depth;
                info.selectiveDepth = context.selectiveDepth;
                
                const uint64_t totalNodes = shared->nodes.load(std::memory_order_relaxed);
                info.nodes = totalNodes;

                info.time = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - start).count();

                info.nodesPerSecond = totalNodes * 1000 / static_cast<uint64_t>(std::max<uint64_t>(1, info.time));

                info.currentMove = move;
                info.currentMoveNumber = static_cast<int>(moveIndex + 1);
                info.hasCurrentMove = true;

                onInfo(info);
            }

            Undo undo = makeMove(position, move);

            int score = 0;

            bool completed = negamax(position, depth - 1, 1, -beta, -alpha, context, tt, score);
            score = -score;

            unmakeMove(position, move, undo);

            if (!completed) {
                completedIteration = false;
                break;
            }

            if (score > iterationBestScore) {
                iterationBestScore = score;
                iterationBestMove = move;
                iterationHasMove = true;

                context.pv[0][0] = move;

                for (int i = 1; i < context.pvLength[1]; ++i) {
                    context.pv[0][i] = context.pv[1][i];
                }

                context.pvLength[0] = context.pvLength[1];
            }

            alpha = std::max(alpha, score);
        }

        if (!completedIteration || !iterationHasMove) {
            break;
        }

        result.bestMove = iterationBestMove;
        result.score = iterationBestScore;
        result.depth = depth;
        result.hasMove = true;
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

        if (context.softDeadline && Clock::now() >= *context.softDeadline) {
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