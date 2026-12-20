#include "../test_framework.hpp"
#include "perft.hpp"

#include "chess/fen.hpp"

using namespace athena;

namespace {

constexpr std::string_view STARTING_POSITION =
    "rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

}

TEST(Perft_StartingPosition_Depth1) {
    Position position = fromFen(STARTING_POSITION);

    EXPECT_EQ(20ULL, athena::Test::perft(position, 1));
}

TEST(Perft_StartingPosition_Depth2) {
    Position position = fromFen(STARTING_POSITION);

    EXPECT_EQ(400ULL, athena::Test::perft(position, 2));
}

TEST(Perft_StartingPosition_Depth3) {
    Position position = fromFen(STARTING_POSITION);

    EXPECT_EQ(8902ULL, athena::Test::perft(position, 3));
}

TEST(Perft_StartingPosition_Depth4) {
    Position position = fromFen(STARTING_POSITION);

    EXPECT_EQ(197281ULL, athena::Test::perft(position, 4));
}