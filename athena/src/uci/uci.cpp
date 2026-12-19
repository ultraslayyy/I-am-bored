#include "uci/uci.hpp"

#include "chess/bit.hpp"
#include "chess/fen.hpp"
#include "chess/chess.hpp"

#include <algorithm>
#include <iostream>
#include <ranges>
#include <sstream>

namespace athena {

namespace {

constexpr std::string_view START_FEN = "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

std::vector<std::string> tokenise(const std::string& input) {
    std::istringstream stream(input);

    std::vector<std::string> tokens;
    std::string token;

    while (stream >> token) {
        tokens.push_back(token);
    }

    return tokens;
}

int parseInt(const std::string& value) {
    std::size_t consumed = 0;

    int result = std::stoi(value, &consumed);

    if (consumed != value.size()) {
        throw std::invalid_argument("Invalid integer.");
    }

    return result;
}

bool isGoParameter(const std::string& token) {
    static constexpr std::string_view parameters[] = {
        "depth", "nodes", "movetime",
        "wtime", "btime",
        "winc", "binc",
        "movestogo", "infinite",
        "ponder", "searchmoves", "mate"
    };

    return std::ranges::any_of(parameters, [&](std::string_view parameter) {
        return parameter == token;
    });
}

} // namespace

UCI::UCI() : position_(fromFen(START_FEN)), tt_(std::make_unique<Search::TranspositionTable>(64)) {
    openingBook_.load(bookFile_);
}

UCI::~UCI() {
    stopSearch();
}

void UCI::loop() {
    std::string command;

    while (std::getline(std::cin, command)) {
        try {
            handleCommand(command);
        } catch (const std::exception& exception) {
            send("info string error: " + std::string(exception.what()));
        }

        if (command == "quit") {
            break;
        }
    }

    stopSearch();
}

void UCI::send(const std::string& message) {
    std::lock_guard lock(outputMutex_);

    std::cout << message << '\n';
    std::cout.flush();
}

void UCI::handleCommand(const std::string& command) {
    if (command.empty()) {
        return;
    }

    auto tokens = tokenise(command);

    if (tokens.empty()) {
        return;
    }

    const std::string& name = tokens[0];

    if (name == "uci") {
        identify();
    } else if (name == "isready") {
        ready();
    } else if (name == "ucinewgame") {
        newGame();
    } else if (name == "position") {
        handlePosition(command);
    } else if (name == "go") {
        handleGo(command);
    } else if (name == "stop") {
        stopSearch();
    } else if (name == "setoption") {
        handleSetOption(command);
    } else if (name == "debug") {
        if (tokens.size() != 2) {
            throw std::invalid_argument("Expected 'debug on' or 'debug off'.");
        }

        if (tokens[1] == "on") {
            debug_ = true;
        } else if (tokens[1] == "off") {
            debug_ = false;
        } else {
            throw std::invalid_argument("Invalid debug setting.");
        }
    } else if (name == "ponderhit") {
        handlePonderHit();
    } else if (name == "quit") {
        stopSearch();
    }
}

void UCI::identify() {
    send("id name Lynx");
    send("id author Ultra");

    // General
    send("option name Move Overhead type spin default 10 min 0 max 5000");
    send("option name Ponder type check default false");
    send("option name Threads type spin default 1 min 1 max 64");

    // Hash
    send("option name Hash type spin default 64 min 1 max 4096");
    send("option name Clear Hash type button");

    // Book
    send("option name OwnBook type check default true");
    send("option name BookFile type string default book.bin");
    send("option name Book Depth type spin default 16 min 0 max 100");

    send("uciok");
}

void UCI::ready() {
    send("readyok");
}

void UCI::newGame() {
    stopSearch();

    tt_->clear();
}

static bool parseMove(const Position& position, const std::string& text, Move& result) {
    MoveList moves;
    generateLegalMoves(position, moves);

    for (const Move& move : moves) {
        if (moveToUci(move) == text) {
            result = move;
            return true;
        }
    }

    return false;
}

void UCI::handlePosition(const std::string& command) {
    stopSearch();

    auto tokens = tokenise(command);

    if (tokens.size() < 2) {
        throw std::invalid_argument("Missing position.");
    }

    Position newPosition;

    std::size_t index = 1;

    if (tokens[index] == "startpos") {
        newPosition = fromFen(START_FEN);
        ++index;
    } else if (tokens[index] == "fen") {
        ++index;

        if (tokens.size() < index + 6) {
            throw std::invalid_argument("Incomplete FEN.");
        }

        std::string fen;

        for (int i = 0; i < 6; ++i) {
            if (i) {
                fen += ' ';
            }

            fen += tokens[index++];
        }

        newPosition = fromFen(fen);
    } else {
        throw std::invalid_argument("Unknown position format.");
    }

    if (index < tokens.size()) {
        if (tokens[index] != "moves") {
            throw std::invalid_argument("Expected moves.");
        }

        ++index;

        for (; index < tokens.size(); ++index) {
            Move move{};

            if (!parseMove(newPosition, tokens[index], move)) {
                throw std::invalid_argument("Illegal move in position command: " + tokens[index]);
            }

            makeMove(newPosition, move);
            ++currentGamePly_;
        }
    }

    position_ = newPosition;
    currentGamePly_ = 0;
}

void UCI::handleGo(const std::string& command) {
    auto tokens = tokenise(command);

    Search::SearchLimits limits{};

    for (std::size_t i = 1; i < tokens.size(); ++i) {
        const std::string& token = tokens[i];

        auto readValue = [&]() -> int {
            if (++i >= tokens.size()) {
                throw std::invalid_argument("Missing value for " + token);
            }

            return parseInt(tokens[i]);
        };

        if (token == "depth") {
            limits.depth = readValue();
        } else if (token == "nodes") {
            limits.nodes = static_cast<uint64_t>(readValue());
        } else if (token == "movetime") {
            limits.moveTime = readValue();
        } else if (token == "wtime") {
            limits.whiteTime = readValue();
        } else if (token == "btime") {
            limits.blackTime = readValue();
        } else if (token == "winc") {
            limits.whiteIncrement = readValue();
        } else if (token == "binc") {
            limits.blackIncrement = readValue();
        } else if (token == "movestogo") {
            limits.movesToGo = readValue();
        } else if (token == "infinite") {
            limits.infinite = true;
        } else if (token == "ponder") {
            limits.ponder = true;
        } else if (token == "searchmoves") {
            ++i;

            if (i >= tokens.size() || isGoParameter(tokens[i])) {
                throw std::invalid_argument("searchmoves requires at least one move.");
            }

            for (; i < tokens.size() && !isGoParameter(tokens[i]); ++i) {
                Move move{};

                if (!parseMove(position_, tokens[i], move)) {
                    throw std::invalid_argument("Illegal searchmove: " + tokens[i]);
                }

                limits.searchMoves.push_back(move);
            }

            --i;
        } else if (token == "mate") {
            // mate-in-N -> maximum search depth.
            limits.depth = std::min(2 * readValue(), 128);
        } else {
            throw std::invalid_argument("Unknown go parameter: " + token);
        }
    }

    limits.depth = std::clamp(limits.depth, 1, 128);

    if (limits.moveTime < 0 || limits.whiteTime < -1 || limits.blackTime < -1 || limits.whiteIncrement < 0 || limits.blackIncrement < 0 || limits.movesToGo < 0) {
        throw std::invalid_argument("Invalid search limits.");
    }

    limits.threads = threads_;

    limits.moveOverhead = moveOverhead_;

    startSearch(limits);
}

void UCI::startSearch(const Search::SearchLimits& limits) {
    stopSearch();

    // Search a private copy so the command loop's position
    // cannot be modified by the search thread.
    Position searchPosition = position_;

    Search::SearchLimits searchLimits = limits;

    activeMoveTime_ = limits.infinite ? 0 : limits.moveTime;

    activeSearchControl_ = nullptr;

    if (limits.ponder) {
        activeSearchControl_ = std::make_shared<Search::SearchControl>();
        searchLimits.control = activeSearchControl_;
    }

    const int searchGamePly   = currentGamePly_;
    const int searchBookDepth = bookDepth_;

    searchThread_ = std::jthread(
        [this, searchPosition, searchLimits, searchGamePly, searchBookDepth](std::stop_token stopToken) mutable {

            auto start = std::chrono::steady_clock::now();

            auto onInfo = [this, start](const Search::SearchInfo& info) {
                std::ostringstream output;

                output << "info";
                output << " depth " << info.depth;
                output << " seldepth " << info.selectiveDepth;

                if (info.hasCurrentMove) {
                    output << " currmove " << moveToUci(info.currentMove);
                    output << " currmovenumber " << info.currentMoveNumber;

                    send(output.str());
                    return;
                }

                constexpr int MATE_THRESHOLD = 29000;

                if (std::abs(info.score) >= MATE_THRESHOLD) {
                    int distance = Search::MATE_SCORE - std::abs(info.score);

                    int mateMoves = (distance + 1) / 2;

                    if (info.score < 0) {
                        mateMoves = -mateMoves;
                    }

                    output << " score mate " << mateMoves;
                } else {
                    output << " score cp " << info.score;
                }

                output << " nodes " << info.nodes;
                output << " time " << info.time;
                output << " nps " << info.nodesPerSecond;

                if (info.hashfull >= 0) {
                    output << " hashfull " << info.hashfull;
                }

                if (!info.principalVariation.empty()) {
                    output << " pv";

                    for (const Move& move : info.principalVariation) {
                        output << ' ' << moveToUci(move);
                    }
                }

                send(output.str());
            };

            Search::SearchResult result = Search::findBestMove(
                searchPosition,
                searchLimits,
                *tt_,
                stopToken,
                onInfo,
                ownBook_ && openingBook_.isLoaded() ? &openingBook_ : nullptr,
                &bookRng_,
                searchGamePly,
                searchBookDepth
            );

            if (result.hasMove) {
                send("bestmove " + moveToUci(result.bestMove));
            } else {
                send("bestmove 0000");
            }
        }
    );
}

void UCI::stopSearch() {
    if (searchThread_.joinable()) {
        searchThread_.request_stop();
        searchThread_.join();
    }

    activeSearchControl_.reset();
    activeMoveTime_ = 0;
}

void UCI::handleSetOption(const std::string& command) {
    stopSearch();

    auto tokens = tokenise(command);

    if (tokens.size() < 3 || tokens[1] != "name") {
        throw std::invalid_argument("Invalid setoption command.");
    }

    std::size_t valueIndex = 2;

    std::string optionName;

    while (valueIndex < tokens.size() && tokens[valueIndex] != "value") {
        if (!optionName.empty()) {
            optionName += ' ';
        }

        optionName += tokens[valueIndex++];
    }

    std::string value;

    if (valueIndex < tokens.size()) {
        ++valueIndex;

        if (valueIndex >= tokens.size()) {
            throw std::invalid_argument("Missing option value");
        }

        for (; valueIndex < tokens.size(); ++valueIndex) {
            if (!value.empty()) {
                value += ' ';
            }

            value += tokens[valueIndex];
        }
    }

    if (optionName == "Hash") {
        int size = parseInt(value);

        if (size < 1 || size > 4096) {
            throw std::invalid_argument("Hash must be between 1 and 4096.");
        }

        hashSize_ = size;

        tt_ = std::make_unique<Search::TranspositionTable>(static_cast<std::size_t>(hashSize_));
    } else if (optionName == "Move Overhead") {
        int overhead = parseInt(value);

        if (overhead < 0 || overhead > 5000) {
            throw std::invalid_argument("Move Overhead must be between 0 and 5000.");
        }

        moveOverhead_ = overhead;
    } else if (optionName == "Ponder") {
        if (value == "true") {
            ponderEnabled_ = true;
        } else if (value == "false") {
            ponderEnabled_ = false;
        } else {
            throw std::invalid_argument("Ponder must be true or false.");
        }
    } else if (optionName == "Threads") {
        int threads = parseInt(value);

        if (threads < 1 || threads > 64) {
            throw std::invalid_argument("Threads must be between 1 and 64.");
        }

        threads_ = threads;
    } else if (optionName == "Clear Hash") {
        if (!value.empty()) {
            throw std::invalid_argument("Clear Hash does not accept a value.");
        }

        tt_->clear();
    } else if (optionName == "OwnBook") {
        if (value == "true") {
            ownBook_ = true;
        } else if (value == "false") {
            ownBook_ = false;
        } else {
            throw std::invalid_argument("OwnBook must be true of false.");
        }
    } else if (optionName == "BookFile") {
        if (value.empty()) {
            throw std::invalid_argument("BookFile requires a path.");
        }

        if (!openingBook_.load(value)) {
            throw std::runtime_error("Failed to load opening book: " + value);
        }
        
        bookFile_ = value;

        send("info string Loaded opening book: " + bookFile_ + " (" + std::to_string(openingBook_.size()) + " entries)");
    } else if (optionName == "Book Depth") {
        const int depth = parseInt(value);

        if (depth < 0 || depth > 100) {
            throw std::invalid_argument("Book Depth must be between 0 and 100.");
        }

        bookDepth_ = depth;
    }
}

void UCI::handlePonderHit() {
    if (!activeSearchControl_) {
        return;
    }

    if (activeSearchControl_->ponderHit.load(std::memory_order_acquire)) {
        return;
    }

    if (activeMoveTime_ > 0) {
        const int time = std::max(1, activeMoveTime_ - 5);

        const auto deadline = std::chrono::steady_clock::now() + std::chrono::milliseconds(time);
        const auto deadlineNs = std::chrono::duration_cast<std::chrono::nanoseconds>(deadline.time_since_epoch()).count();

        activeSearchControl_->deadlineNs.store(deadlineNs, std::memory_order_release);
    }

    Search::ponderHit(activeSearchControl_);
}

} // namespace athena