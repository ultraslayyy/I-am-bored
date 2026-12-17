#include "chess.hpp"
#include "evaluation.hpp"
#include "search.hpp"
#include "zobrist.hpp"

#include <iostream>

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

    constexpr auto START_FEN = "r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1";
                               //"rnbqkbnr/pppppppp/8/8/8/8/PPPPPPPP/RNBQKBNR w KQkq - 0 1";

    try {
        Position position = fromFen(START_FEN);

        //perftDivide(position, 4);

        std::cout << "Board evaluation: " << Evaluation::evaluate(position) << "\n";

        // Searching
        Search::SearchResult result = Search::findBestMove(position, 4);

        std::cout << "Depth: " << result.depth << '\n';
        std::cout << "Score: " << result.score << '\n';
        std::cout << "Nodes: " << result.nodes << '\n';

        if (result.hasMove) {
            std::cout << "Best move: " << moveToUci(result.bestMove) << '\n';
        }
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        return 1;
    }

    return 0;
}