#include "tt/transposition_table.hpp"

#include <optional>

namespace athena::Search {

TranspositionTable::TranspositionTable(std::size_t megabytes) {
    const std::size_t bytes = megabytes * 1024 * 1024;

    const std::size_t count = std::max<std::size_t>(1, bytes / sizeof(TTEntry));

    entries_.resize(count);
}

void TranspositionTable::clear() {
    std::lock_guard lock(mutex_);

    std::fill(entries_.begin(), entries_.end(), TTEntry{});
}

std::optional<TTEntry> TranspositionTable::probe(uint64_t key) const {
    std::lock_guard lock(mutex_);

    if (entries_.empty()) {
        return std::nullopt;
    }

    const std::size_t index = key % entries_.size();

    const TTEntry& entry = entries_[index];

    if (!entry.occupied || entry.key != key) {
        return std::nullopt;
    }

    return entry;
}

void TranspositionTable::store(uint64_t key, int depth, int score, Bound bound, Move bestMove, bool hasMove) {
    if (entries_.empty()) {
        return;
    }

    const std::size_t index = key % entries_.size();

    TTEntry& entry = entries_[index];

    if (entry.occupied) {
        if (entry.key != key && entry.depth > depth) {
            return;
        }

        if (entry.key == key && entry.depth > depth && bound != Bound::Exact) {
            return;
        }
    }

    entry.key      = key;
    entry.depth    = depth;
    entry.score    = score;
    entry.bound    = bound;
    entry.bestMove = bestMove;
    entry.hasMove  = hasMove;
    entry.occupied = true;
}

std::size_t TranspositionTable::size() const {
    return entries_.size();
}

int TranspositionTable::hashfull() const {
    if (entries_.empty()) {
        return 0;
    }

    constexpr std::size_t SAMPLE_SIZE = 1000;

    const std::size_t count = std::min(entries_.size(), SAMPLE_SIZE);

    std::size_t occupied = 0;

    for (std::size_t i = 0; i < count; ++i) {
        if (entries_[i].occupied) {
            ++occupied;
        }
    }

    return static_cast<int>(occupied * 1000 / count);
}

} // namespace athena::Search