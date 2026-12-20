#include "perft.hpp"

#include "chess/chess.hpp"

#include <ostream>

namespace athena::Test {

uint64_t perft(Position& position, int depth) {
    if (depth == 0) {
        return 1;
    }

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

void divide(Position& position, int depth, std::ostream& output) {
    if (depth <= 0) {
        output << "Total: 1\n";
        return;
    }

    MoveList moves;
    generateLegalMoves(position, moves);

    uint64_t total = 0;

    for (const Move& move : moves) {
        Undo undo = makeMove(position, move);

        const uint64_t nodes = perft(position, depth - 1);

        unmakeMove(position, move, undo);

        // We'll add proper UCI move formatting shortly.
        output << static_cast<int>(move.from())
               << " -> "
               << static_cast<int>(move.to())
               << ": "
               << nodes << '\n';

        total += nodes;
    }

    output << "Total: " << total << '\n';
}

}