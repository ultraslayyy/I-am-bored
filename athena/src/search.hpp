#pragma once

#include "chess_types.hpp"

namespace athena::Search {

constexpr int MATE_SCORE     = 30000;
constexpr int INFINITY_SCORE = 30000;

struct SearchResult {
    Move bestMove{};
    int score = 0;
    uint64_t nodes = 0;
    int depth = 0;
    bool hasMove = false;
};

SearchResult findBestMove(Position& position, int depth);

} // namespace athena::Search