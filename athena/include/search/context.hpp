#pragma once

#include "chess/chess_types.hpp"
#include "search/search.hpp"

#include <array>
#include <chrono>
#include <memory>
#include <stop_token>
#include <optional>

namespace athena::Search {

struct SharedSearchState {
    std::atomic<bool>     stopped{false};
    std::atomic<uint64_t> nodes{0};

    uint64_t nodeLimit = 0;
};

constexpr int MAX_SEARCH_PLY = 128;
constexpr int MAX_KILLER_MOVES = 2;

constexpr int MAX_HISTORY_SCORE = 16384;

struct KillerMove {
    Move move{};
    bool valid = false;
};

using Clock = std::chrono::steady_clock;

struct SearchContext {
    std::array<std::array<KillerMove, MAX_KILLER_MOVES>, MAX_SEARCH_PLY> killers{};

    std::array<std::array<std::array<int, 64>, 64>, 2> history{};

    // Principal variation
    std::array<std::array<Move, MAX_SEARCH_PLY>, MAX_SEARCH_PLY> pv{};

    std::array<int, MAX_SEARCH_PLY> pvLength{};

    std::array<int, MAX_SEARCH_PLY> staticEval{};
    std::array<bool, MAX_SEARCH_PLY> staticEvalValid{};

    uint64_t nodes = 0;

    int selectiveDepth = 0;

    std::stop_token stopToken{};

    std::optional<Clock::time_point> softDeadline;
    std::optional<Clock::time_point> hardDeadline;

    std::shared_ptr<SearchControl> control;

    bool stopped = false;

    std::shared_ptr<SharedSearchState> shared;

    bool shouldStop();

    void visitNode(int ply);
};

void storeKillerMove(SearchContext& context, int ply, const Move& move);
void updateHistory(SearchContext& context, Colour side, const Move& move, int depth, bool success);

} // namespace athena::Search