#include "chess/bit.hpp"
#include "chess/fen.hpp"
#include "zobrist/zobrist.hpp"

#include <charconv>
#include <limits>
#include <sstream>

namespace athena {

// Forsyth-Edwards Notation (FEN)

static PieceType pieceTypeFromChar(char c) {
    switch (static_cast<char>(std::tolower(static_cast<unsigned char>(c)))) {
        case 'p': return PieceType::Pawn;
        case 'n': return PieceType::Knight;
        case 'b': return PieceType::Bishop;
        case 'r': return PieceType::Rook;
        case 'q': return PieceType::Queen;
        case 'k': return PieceType::King;
        default:
            throw std::invalid_argument("Invalid FEN piece.");
    }
}

static char pieceChar(PieceType type, Colour colour) {
    constexpr char symbols[] = "PNBRQK";

    char c = symbols[static_cast<int>(type)];

    if (colour == Colour::Black) {
        c = static_cast<char>(std::tolower(c));
    }

    return c;
}

static Square squareFromString(const std::string& str) {
    if (str == "-") {
        return NO_SQUARE;
    }

    if (str.size() != 2 || str[0] < 'a' || str[0] > 'h' || str[1] < '1' || str[1] > '8') {
        throw std::invalid_argument("Invalid FEN en passant square.");
    }

    return makeSquare(str[0] - 'a', str[1] - '1');
}

Position fromFen(std::string_view fen) {
    std::istringstream stream{std::string(fen)};

    std::string board;
    std::string turn;
    std::string castling;
    std::string ep;
    std::string halfMove;
    std::string fullMove;
    std::string extra;

    if (!(stream >> board >> turn >> castling >> ep >> halfMove >> fullMove) || (stream >> extra)) {
        throw std::invalid_argument("Invalid FEN. Expected exactly six fields.");
    }

    Position pos{};

    auto parseCounter = [](std::string_view str) -> std::uint64_t {
        std::uint64_t value{};

        auto [ptr, ec] = std::from_chars(str.data(), str.data() + str.size(), value);

        if (ec != std::errc{} || ptr != str.data() + str.size()) {
            throw std::invalid_argument("Invalid FEN counter.");
        }

        return value;
    };

    const auto halfmoveValue = parseCounter(halfMove);
    const auto fullmoveValue = parseCounter(fullMove);
    
    if (fullmoveValue == 0 || fullmoveValue > std::numeric_limits<uint16_t>::max() || halfmoveValue > std::numeric_limits<uint16_t>::max()) {
        throw std::invalid_argument("Invalid FEN counters.");
    }

    pos.halfmoveClock = static_cast<uint16_t>(halfmoveValue);
    pos.fullmoveNumber = static_cast<uint16_t>(fullmoveValue);

    auto isPieceChar = [](char c) {
        switch (c) {
            case 'P': case 'N': case 'B': case 'R': case 'Q': case 'K':
            case 'p': case 'n': case 'b': case 'r': case 'q': case 'k':
                return true;
            default:
                return false;
        }
    };

    int rank = 7;
    std::size_t start = 0;

    while (true) {
        const auto end = board.find('/', start);
        const auto row = std::string_view{board}.substr(start, end == std::string::npos ? board.size() - start : end - start);

        if (rank < 0) {
            throw std::invalid_argument("Invalid FEN: too many ranks");
        }

        int file = 0;
        bool previousWasDigit = false;

        for (char c : row) {
            if (c >= '1' && c <= '8') {
                if (previousWasDigit) {
                    throw std::invalid_argument("Invalid FEN: consecutive empty-square counts.");
                }

                file += c - '0';
                previousWasDigit = true;
            } else {
                if (!isPieceChar(c) || file >= 8) {
                    throw std::invalid_argument("Invalid FEN piece placement.");
                }

                const PieceType type = pieceTypeFromChar(c);
                const Colour colour = std::isupper(static_cast<unsigned char>(c)) ? Colour::White : Colour::Black;

                if (type == PieceType::Pawn && (rank == 0 || rank == 7)) {
                    throw std::invalid_argument("Invalid FEN: pawn on back rank.");
                }

                const Square square = makeSquare(file++, rank);

                pos.pieces[pieceIndex(colour, type)] |= bit(square);

                previousWasDigit = false;
            }

            if (file > 8) {
                throw std::invalid_argument("Invalid FEN rank dimensions.");
            }
        }

        if (file != 8) {
            throw std::invalid_argument("Invalid FEN rank dimensions.");
        }

        if (end == std::string::npos) {
            break;
        }

        start = end + 1;
        --rank;
    }

    if (rank != 0) {
        throw std::invalid_argument("Invalid FEN: expected exactly eight ranks.");
    }

    if (turn == "w") {
        pos.sideToMove = Colour::White;
    } else if (turn == "b") {
        pos.sideToMove = Colour::Black;
    } else {
        throw std::invalid_argument("Invalid FEN side to move.");
    }

    pos.castlingRights = 0;

    if (castling != "-") {
        for (char c : castling) {
            std::uint8_t right{};

            switch (c) {
                case 'K': right = 1; break;
                case 'Q': right = 2; break;
                case 'k': right = 4; break;
                case 'q': right = 8; break;
                default:
                    throw std::invalid_argument("Invalid FEN castling rights.");
            }

            if (pos.castlingRights & right) {
                throw std::invalid_argument("Invalid FEN: duplicate castling right.");
            }

            pos.castlingRights |= right;
        }
    }

    if (ep == "-") {
        pos.enPassant = squareFromString(ep);
    } else {
        const char expectedRank = pos.sideToMove == Colour::White ? '6' : '3';

        if (ep.size() != 2 || ep[0] < 'a' || ep[0] > 'h' || ep[1] != expectedRank) {
            throw std::invalid_argument("Invalid FEN en passant square.");
        }

        pos.enPassant = squareFromString(ep);

        constexpr std::array pieceTypes{
            PieceType::Pawn,
            PieceType::Knight,
            PieceType::Bishop,
            PieceType::Rook,
            PieceType::Queen,
            PieceType::King
        };

        for (Colour colour : {Colour::White, Colour::Black}) {
            for (PieceType type : pieceTypes) {
                if (pos.getPieces(colour, type) & bit(pos.enPassant)) {
                    throw std::invalid_argument("Invalid FEN: occupied en passant square.");
                }
            }
        }
    }

    if (std::popcount(pos.getPieces(Colour::White, PieceType::King)) != 1 || std::popcount(pos.getPieces(Colour::Black, PieceType::King)) != 1) {
        throw std::invalid_argument("FEN must contain exactly one king per side.");
    }

    pos.hash = Zobrist::computeHash(pos);

    return pos;
}

std::string toFen(const Position& pos) {
    std::string result;
    result.reserve(90); // max size of FEN str

    for (int rank = 7; rank >= 0; --rank) {
        int empty = 0;

        for (int file = 0; file < 8; ++file) {
            Square square = makeSquare(file, rank);

            Piece piece;

            if (!pos.pieceAt(square, piece)) {
                ++empty;
                continue;
            }

            if (empty > 0) {
                result += static_cast<char>('0' + empty);
                empty = 0;
            }

            result += pieceChar(piece.type, piece.colour);
        }

        if (empty > 0) {
            result += static_cast<char>('0' + empty);
        }

        if (rank > 0) {
            result += '/';
        }
    }

    result += pos.sideToMove == Colour::White ? " w " : " b ";

    if (pos.castlingRights == 0) {
        result += "-";
    } else {
        if (pos.castlingRights & 1) result += 'K';
        if (pos.castlingRights & 2) result += 'Q';
        if (pos.castlingRights & 4) result += 'k';
        if (pos.castlingRights & 8) result += 'q';
    }

    result += ' ';

    if (pos.enPassant == NO_SQUARE) {
        result += '-';
    } else {
        result += static_cast<char>('a' + fileOf(pos.enPassant));
        result += static_cast<char>('1' + rankOf(pos.enPassant));
    }

    result += ' ';
    result += std::to_string(pos.halfmoveClock);
    result += ' ';
    result += std::to_string(pos.fullmoveNumber);

    return result;
}

} // namespace athena