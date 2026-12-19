#include "opening/polyglot.hpp"
#include "opening/polyglot_random.hpp"

#include <algorithm>
#include <fstream>

namespace athena::Opening {

namespace {

constexpr std::size_t ENTRY_SIZE = 16;

uint64_t readU64BE(const uint8_t* data) {
    uint64_t value = 0;

    for (int i = 0; i < 8; ++i) {
        value = (value << 8) | data[i];
    }

    return value;
}

uint32_t readU32BE(const uint8_t* data) {
    uint32_t value = 0;

    for (int i = 0; i < 4; ++i) {
        value = (value << 8) | data[i];
    }

    return value;
}

uint16_t readU16BE(const uint8_t* data) {
    return static_cast<uint16_t>((static_cast<uint16_t>(data[0]) << 8) | static_cast<uint16_t>(data[1]));
}

PolyglotEntry decodeEntry(const uint8_t* data) {
    return {
        .key    = readU64BE(data),
        .move   = readU16BE(data + 8),
        .weight = readU16BE(data + 10),
        .learn  = readU32BE(data + 12)
    };
}

} // namespace

bool PolyglotBook::load(const std::filesystem::path& path) {
    std::ifstream file(path, std::ios::binary | std::ios::ate);

    if (!file) {
        return false;
    }

    const std::streampos end = file.tellg();

    if (end < 0) {
        return false;
    }

    const auto fileSize = static_cast<uint64_t>(end);

    if (fileSize % ENTRY_SIZE != 0) {
        return false;
    }

    const uint64_t entryCount = fileSize / ENTRY_SIZE;

    if (entryCount > std::numeric_limits<std::size_t>::max()) {
        return false;
    }

    file.seekg(0, std::ios::beg);

    if (!file) {
        return false;
    }

    std::vector<uint8_t> bytes(static_cast<std::size_t>(fileSize));

    if (!bytes.empty()) {
        file.read(reinterpret_cast<char*>(bytes.data()), static_cast<std::streamsize>(bytes.size()));

        if (!file) {
            return false;
        }
    }

    std::vector<PolyglotEntry> loaded;
    loaded.reserve(static_cast<std::size_t>(entryCount));

    for (std::size_t offset = 0; offset < bytes.size(); offset += ENTRY_SIZE) {
        loaded.push_back(decodeEntry(bytes.data() + offset));
    }

    if (!std::is_sorted(loaded.begin(), loaded.end(), [](const PolyglotEntry& lhs, const PolyglotEntry& rhs) {
        return lhs.key < rhs.key;
    })) {
        return false;
    }

    entries_ = std::move(loaded);

    return true;
}

void PolyglotBook::unload() {
    entries_.clear();
}

bool PolyglotBook::isLoaded() const {
    return !entries_.empty();
}

std::size_t PolyglotBook::size() const {
    return entries_.size();
}

std::vector<PolyglotEntry> PolyglotBook::find(uint64_t key) const {
    const auto first = std::lower_bound(entries_.begin(), entries_.end(), key, [](const PolyglotEntry& entry, uint64_t value) {
        return entry.key < value;
    });

    const auto last = std::upper_bound(first, entries_.end(), key, [](uint64_t value, const PolyglotEntry& entry) {
        return value < entry.key;
    });

    return {first, last};
}

uint64_t polyglotHash(const Position& position) {
    uint64_t hash = 0;

    for (Colour colour : {Colour::Black, Colour::White}) {
        for (int type = 0; type < 6; ++type) {
            const auto pieceType = static_cast<PieceType>(type);
            const int pieceIndex = type * 2 + (colour == Colour::White ? 1 : 0);

            Bitboard pieces = position.getPieces(colour, pieceType);

            for (int square = 0; square < 64; ++square) {
                if (pieces & (Bitboard{1} << square)) {
                    hash ^= POLYGLOT_RANDOM[64 * pieceIndex + square];
                }
            }
        }
    }

    for (int i = 0; i < 4; ++i) {
        if (position.castlingRights & (1u << i)) {
            hash ^= POLYGLOT_RANDOM[768 + i];
        }
    }

    if (position.enPassant != NO_SQUARE) {
        const int epSquare = static_cast<int>(position.enPassant);
        const int epFile   = epSquare % 8;

        const int pawnRank   = position.sideToMove == Colour::White ? 4 : 3;
        const Bitboard pawns = position.getPieces(position.sideToMove, PieceType::Pawn);

        bool canCapture = false;

        for (int fileOffset : {-1, 1}) {
            const int file = epFile + fileOffset;

            if (file < 0 || file >= 8) {
                continue;
            }

            const int pawnSquare = pawnRank * 8 + file;

            if (pawns & (Bitboard{1} << pawnSquare)) {
                canCapture = true;
                break;
            }
        }

        if (canCapture) {
            hash ^= POLYGLOT_RANDOM[772 + epFile];
        }
    }

    if (position.sideToMove == Colour::White) {
        hash ^= POLYGLOT_RANDOM[780];
    }

    return hash;
}

std::optional<Move> decodePolyglotMove(uint16_t encoded) {
    if (encoded & 0x8000) {
        return std::nullopt;
    }

    const Square from = static_cast<Square>((encoded >> 6) & 0x3F);
    Square to         = static_cast<Square>(encoded & 0x3F);

    const uint8_t promotion = (encoded >> 12) & 0x07;

    PieceType promotionType = PieceType::None;

    switch (promotion) {
        case 0: promotionType = PieceType::None;   break;
        case 1: promotionType = PieceType::Knight; break;
        case 2: promotionType = PieceType::Bishop; break;
        case 3: promotionType = PieceType::Rook;   break;
        case 4: promotionType = PieceType::Queen;  break;
        default:
            return std::nullopt;
    }

    if (from == 4 && to == 7) {
        // wk: e1h1 -> e1g1
        to = 6;
    } else if (from == 4 && to == 0) {
        // wq: e1a1 -> e1c1
        to = 2;
    } else if (from == 60 && to == 63) {
        // bk: e8h8 -> e8g8
        to = 62;
    } else if (from == 60 && to == 56) {
        // bq: e8a8 -> e8c8
        to = 58;
    }

    return Move::create(from, to, promotionType);
}

std::optional<Move> matchLegalMove(uint16_t encoded, const MoveList& legalMoves) {
    const auto decoded = decodePolyglotMove(encoded);

    if (!decoded) {
        return std::nullopt;
    }

    for (const Move& legalMove : legalMoves) {
        if (legalMove == *decoded) {
            return legalMove;
        }
    }

    return std::nullopt;
}

static std::optional<Move> selectWeightedMove(const std::vector<PolyglotEntry>& entries, const MoveList& legalMoves, std::mt19937_64& rng) {
    struct Candidate {
        Move move;
        uint16_t weight;
    };

    std::vector<Candidate> candidates;
    candidates.reserve(entries.size());

    uint64_t totalWeight = 0;

    for (const PolyglotEntry& entry : entries) {
        const auto move = matchLegalMove(entry.move, legalMoves);

        if (!move) {
            continue;
        }

        candidates.push_back({
            .move = *move,
            .weight = entry.weight
        });

        totalWeight += entry.weight;
    }

    if (candidates.empty()) {
        return std::nullopt;
    }

    if (totalWeight == 0) {
        std::uniform_int_distribution<std::size_t> distribution(0, candidates.size() - 1);

        return candidates[distribution(rng)].move;
    }

    std::uniform_int_distribution<uint64_t> distribution(0, totalWeight - 1);

    uint64_t selection = distribution(rng);

    for (const Candidate& candidate : candidates) {
        if (selection < candidate.weight) {
            return candidate.move;
        }

        selection -= candidate.weight;
    }

    return std::nullopt;
}

std::optional<Move> PolyglotBook::probe(uint64_t key, const MoveList& legalMoves, std::mt19937_64& rng) const {
    const auto entries = find(key);

    if (entries.empty()) {
        return std::nullopt;
    }

    return selectWeightedMove(entries, legalMoves, rng);
}

} // namespace athena::Opening