#pragma once

#include "chess/chess_types.hpp"
#include "search/search.hpp"
#include "opening/polyglot.hpp"

#include <memory>
#include <mutex>
#include <thread>

namespace athena {

class UCI {
public:
    UCI();
    ~UCI();

    void loop();

private:
    Position position_;

    std::unique_ptr<Search::TranspositionTable> tt_;

    std::jthread searchThread_;

    std::mutex outputMutex_;

    int hashSize_ = 64;

    std::shared_ptr<Search::SearchControl> activeSearchControl_;

    int activeMoveTime_ = 0;

    bool debug_ = false;

    int moveOverhead_ = 10;

    int threads_ = 1;

    bool ponderEnabled_ = false;

    Opening::PolyglotBook openingBook_;
    std::mt19937_64 bookRng_{std::random_device{}()};

    bool ownBook_ = true;
    std::string bookFile_ = "book.bin";

    int bookDepth_ = 16;
    int currentGamePly_ = 0;

    void handleCommand(const std::string& command);

    void handlePosition(const std::string& command);
    void handleGo(const std::string& command);
    void handleSetOption(const std::string& command);

    void startSearch(const Search::SearchLimits& limits);

    void stopSearch();

    void send(const std::string& message);

    void identify();
    void ready();
    void newGame();

    void handlePonderHit();
};

} // namespace athena