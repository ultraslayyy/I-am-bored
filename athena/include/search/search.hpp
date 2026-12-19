#pragma once

#include "chess/chess_types.hpp"
#include "tt/transposition_table.hpp"
#include "opening/polyglot.hpp"

#include <functional>
#include <memory>
#include <stop_token>

namespace athena::Search {

constexpr int MATE_SCORE     = 30000;
constexpr int INFINITY_SCORE = 32000;

struct SearchControl {
    std::atomic<bool> ponderHit{false};

    std::atomic<int64_t> deadlineNs{0};
};

struct SearchLimits {
    int depth = 64;

    uint64_t nodes = 0;

    int moveTime = 0;

    int whiteTime = -1;
    int blackTime = -1;

    int whiteIncrement = 0;
    int blackIncrement = 0;

    int movesToGo = 0;

    int threads = 1;

    bool infinite = false;
    bool ponder = false;

    int moveOverhead = 30;

    std::vector<Move> searchMoves;

    std::shared_ptr<SearchControl> control;
};

struct SearchInfo {
    int depth = 0;
    int selectiveDepth = 0;

    int score = 0;

    uint64_t nodes = 0;
    uint64_t time  = 0;
    uint64_t nodesPerSecond = 0;

    int hashfull = -1;

    Move currentMove{};
    int currentMoveNumber = 0;
    bool hasCurrentMove   = false;

    std::vector<Move> principalVariation;
};

struct SearchResult {
    Move bestMove{};

    int score = 0;
    uint64_t nodes = 0;

    int depth = 0;

    bool hasMove = false;
};

using InfoCallback = std::function<void(const SearchInfo&)>;

SearchResult findBestMove(Position& position, const SearchLimits& limits, TranspositionTable& tt, std::stop_token stopToken, InfoCallback onInfo = {}, const Opening::PolyglotBook* book = nullptr, std::mt19937_64* bookRng = nullptr, int gamePly = 0, int bookDepth = 16);

void ponderHit(const std::shared_ptr<SearchControl>& control);

} // namespace athena::Search