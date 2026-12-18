#pragma once

#include "chess_types.hpp"

#include <mutex>
#include <optional>
#include <vector>

namespace athena::Search {

enum class Bound : uint8_t {
    Exact,
    LowerBound,
    UpperBound
};

struct TTEntry {
    uint64_t key = 0;
    Move bestMove{};
    int score = 0;
    int depth = -1;
    Bound bound = Bound::Exact;

    bool occupied = false;
    bool hasMove  = false;
};

class TranspositionTable {
public:
    explicit TranspositionTable(std::size_t megabytes = 16);

    void clear();

    std::optional<TTEntry> probe(uint64_t key) const;

    void store(uint64_t key, int depth, int score, Bound bound, Move bestMove, bool hasMove);

    std::size_t size() const {
        return entries_.size();
    }

    int hashfull() const;

private:
    mutable std::mutex mutex_;

    std::vector<TTEntry> entries_;
};

} // namespace athena::Search