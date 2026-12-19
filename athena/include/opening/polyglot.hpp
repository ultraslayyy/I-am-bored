#pragma once

#include "chess/chess_types.hpp"

#include <filesystem>
#include <optional>
#include <random>
#include <vector>

namespace athena::Opening {

struct PolyglotEntry {
    uint64_t key    = 0;
    uint16_t move   = 0;
    uint16_t weight = 0;
    uint32_t learn  = 0;
};

class PolyglotBook {
public:
    bool load(const std::filesystem::path& path);
    void unload();

    bool isLoaded() const;
    std::size_t size() const;

    std::vector<PolyglotEntry> find(uint64_t key) const;

    std::optional<Move> probe(uint64_t key, const MoveList& legalMoves, std::mt19937_64& rng) const;

private:
    std::vector<PolyglotEntry> entries_;
};

uint64_t polyglotHash(const Position& position);

std::optional<Move> decodePolyglotMove(uint16_t encoded);

std::optional<Move> matchLegalMove(uint16_t encoded, const MoveList& legalMoves);

} // namespace athena::Opening