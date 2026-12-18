#include "chess.hpp"
#include "evaluation.hpp"
#include "search.hpp"
#include "zobrist.hpp"
#include "uci.hpp"

using namespace athena;

/*uint64_t perft(Position& position, int depth) {
    if (depth == 0)
        return 1;

    MoveList moves;
    generateLegalMoves(position, moves);

    uint64_t nodes = 0;

    for (const Move& move : moves) {
        Undo undo = makeMove(position, move);

        nodes += perft(position, depth - 1);

        unmakeMove(position, move, undo);
    }

    return nodes;
}

void perftDivide(Position& position, int depth) {
    MoveList moves;
    generateLegalMoves(position, moves);

    uint64_t total = 0;

    for (const Move& move : moves) {
        Undo undo = makeMove(position, move);

        uint64_t nodes = perft(position, depth - 1);
        unmakeMove(position, move, undo);

        std::cout << moveToUci(move)
                  << ": " << nodes << '\n';

        total += nodes;
    }

    std::cout << "\nTotal: " << total << '\n';
}*/

int main() {
    Zobrist::init();

    UCI uci;
    uci.loop();

    return 0;
}