#include "search/context.hpp"

#include <algorithm>

namespace athena::Search {

bool SearchContext::shouldStop() {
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

void SearchContext::visitNode(int ply) {
    ++nodes;
        
    if (shared) {
        shared->nodes.fetch_add(1, std::memory_order_relaxed);
    }

    selectiveDepth = std::max(selectiveDepth, ply);
}

void storeKillerMove(SearchContext& context, int ply, const Move& move) {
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

void updateHistory(SearchContext& context, Colour side, const Move& move, int depth, bool success) {
    int& score = context.history[static_cast<int>(side)][move.from()][move.to()];

    const int bonus = std::min(depth * depth, MAX_HISTORY_SCORE);
    const int adjustment = success ? bonus : -bonus;

    score += adjustment - score * bonus / MAX_HISTORY_SCORE;

    score = std::clamp(score, -MAX_HISTORY_SCORE, MAX_HISTORY_SCORE);
}

} // namespace athena::Search