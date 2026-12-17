#include "chess.hpp"

#include <iostream>
#include <sstream>

#include "zobrist.hpp"

namespace athena {

// Pop least significant bit
static Square popLSB(Bitboard& board) {
    Square square = static_cast<Square>(std::countr_zero(board));
    board &= board - 1;
    return square;
}

Bitboard Position::occupancy(Colour colour) const {
    Bitboard result = 0;

    for (int i = 0; i < PIECE_TYPES; ++i) {
        result |= pieces[pieceIndex(colour, static_cast<PieceType>(i))];
    }

    return result;
}

Bitboard Position::occupancy() const {
    return occupancy(Colour::White) | occupancy(Colour::Black);
}

Bitboard Position::getPieces(Colour colour, PieceType type) const {
    return pieces[pieceIndex(colour, type)];
}

bool Position::occupied(Square square) const {
    return (occupancy() & bit(square)) != 0;
}

bool Position::occupied(Square square, Colour colour) const {
    return (occupancy(colour) & bit(square)) != 0;
}

bool Position::pieceAt(Square square, Piece& result) const {
    Bitboard mask = bit(square);

    for (int colour = 0; colour < 2; ++colour) {
        for (int type = 0; type < PIECE_TYPES; ++type) {
            if (pieces[colour * PIECE_TYPES + type] & mask) {
                result.colour = static_cast<Colour>(colour);
                result.type = static_cast<PieceType>(type);
                return true;
            }
        }
    }

    return false;
}

void Position::clear() {
    pieces.fill(0);

    sideToMove = Colour::White;
    castlingRights = 0;
    enPassant = NO_SQUARE;

    halfmoveClock = 0;
    fullmoveNumber = 1;
}

// Attack tables

namespace Attacks {

static constexpr std::array<std::array<int, 2>, 8> KNIGHT_OFFSETS = {{
    { 1,  2},
    { 2,  1},
    { 2, -1},
    { 1, -2},
    {-1, -2},
    {-2, -1},
    {-2,  1},
    {-1,  2}
}};

static constexpr std::array<std::array<int, 2>, 8> KING_OFFSETS = {{
    { 1,  0},
    { 1,  1},
    { 0,  1},
    {-1,  1},
    {-1,  0},
    {-1, -1},
    { 0, -1},
    { 1, -1}
}};

static constexpr std::array<std::array<int, 2>, 4> BISHOP_DIRECTIONS = {{
    { 1,  1},
    {-1,  1},
    { 1, -1},
    {-1, -1}
}};

static constexpr std::array<std::array<int, 2>, 4> ROOK_DIRECTIONS = {{
    { 1,  0},
    {-1,  0},
    { 0,  1},
    { 0, -1}
}};

static bool validSquare(int file, int rank) {
    return file >= 0 && file < 8 && rank >= 0 && rank < 8;
}

static Bitboard slidingAttacks(Square square, Bitboard occupancy, const auto& directions) {
    Bitboard attacks = 0;

    const int file = fileOf(square);
    const int rank = rankOf(square);

    for (const auto& [df, dr] : directions) {
        int f = file + df;
        int r = rank + dr;

        while (validSquare(f, r)) {
            Square target = makeSquare(f, r);

            attacks |= bit(target);

            if (occupancy & bit(target)) {
                break;
            }

            f += df;
            r += dr;
        }
    }

    return attacks;
}

const Tables& tables() {
    static const Tables instance = [] {
        Tables t;

        for (int square = 0; square < 64; ++square) {
            const int file = fileOf(square);
            const int rank = rankOf(square);

            for (int colour = 0; colour < 2; ++colour) {
                const int direction = colour == 0 ? 1 : -1;

                for (int df : {-1, 1}) {
                    int f = file + df;
                    int r = rank + direction;

                    if (validSquare(f, r)) {
                        t.pawns[colour][square] |= bit(makeSquare(f, r));
                    }
                }
            }

            for (const auto& [df, dr] : KNIGHT_OFFSETS) {
                int f = file + df;
                int r = rank + dr;

                if (validSquare(f, r)) {
                    t.knights[square] |= bit(makeSquare(f, r));
                }
            }

            for (const auto& [df, dr] : KING_OFFSETS) {
                int f = file + df;
                int r = rank + dr;

                if (validSquare(f, r)) {
                    t.kings[square] |= bit(makeSquare(f, r));
                }
            }
        }

        return t;
    }();

    return instance;
}

Bitboard pawn(Colour colour, Square square) {
    return tables().pawns[static_cast<int>(colour)][square];
}

Bitboard knight(Square square) {
    return tables().knights[square];
}

Bitboard king(Square square) {
    return tables().kings[square];
}

Bitboard bishop(Square square, Bitboard occupancy) {
    return slidingAttacks(square, occupancy, BISHOP_DIRECTIONS);
}

Bitboard rook(Square square, Bitboard occupancy) {
    return slidingAttacks(square, occupancy, ROOK_DIRECTIONS);
}

Bitboard queen(Square square, Bitboard occupancy) {
    return bishop(square, occupancy) | rook(square, occupancy);
}

Bitboard from(PieceType type, Colour colour, Square square, Bitboard occupancy) {
    switch (type) {
        case PieceType::Pawn:
            return pawn(colour, square);

        case PieceType::Knight:
            return knight(square);

        case PieceType::Bishop:
            return bishop(square, occupancy);

        case PieceType::Rook:
            return rook(square, occupancy);

        case PieceType::Queen:
            return queen(square, occupancy);

        case PieceType::King:
            return king(square);

        default:
            return 0;
    }
}

} // namespace Attacks

// FEN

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

    Position pos;

    if (!(stream >> board >> turn >> castling >> ep >> pos.halfmoveClock >> pos.fullmoveNumber)) {
        throw std::invalid_argument("Incomplete FEN.");
    }

    int rank = 7;
    int file = 0;

    for (char c : board) {
        if (c == '/') {
            if (file != 8 || rank == 0) {
                throw std::invalid_argument("Invalid FEN board.");
            }

            --rank;
            file = 0;
            continue;
        }

        if (c >= '1' && c <= '8') {
            file += c - '0';

            if (file > 8) {
                throw std::invalid_argument("Invalid FEN rank.");
            }

            continue;
        }

        if (file >= 8 || rank < 0) {
            throw std::invalid_argument("Invalid FEN board.");
        }

        PieceType type = pieceTypeFromChar(c);

        Colour colour = std::isupper(static_cast<unsigned char>(c)) ? Colour::White : Colour::Black;

        Square square = makeSquare(file++, rank);

        pos.pieces[pieceIndex(colour, type)] |= bit(square);
    }

    if (rank != 0 || file != 8) {
        throw std::invalid_argument("Invalid FEN board dimensions.");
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
            switch (c) {
                case 'K': pos.castlingRights |= 1; break;
                case 'Q': pos.castlingRights |= 2; break;
                case 'k': pos.castlingRights |= 4; break;
                case 'q': pos.castlingRights |= 8; break;
                default:
                    throw std::invalid_argument("Invalid FEN castling rights.");
            }
        }
    }

    pos.enPassant = squareFromString(ep);

    if (std::popcount(pos.getPieces(Colour::White, PieceType::King)) != 1 ||
        std::popcount(pos.getPieces(Colour::Black, PieceType::King)) != 1) {
        throw std::invalid_argument("FEN must contain exactly one king per side.");
    }

    if (/*pos.halfmoveClock > 65535 ||*/ pos.fullmoveNumber == 0) {
        throw std::invalid_argument("Invalid FEN counters.");
    }

    pos.hash = Zobrist::computeHash(pos);

    return pos;
}

std::string toFen(const Position& pos) {
    std::string result;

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

// Print board

void printBoard(const Position& pos) {
    constexpr char symbols[] = "PNBRQK";

    std::cout << '\n';

    for (int rank = 7; rank >= 0; --rank) {
        std::cout << rank + 1 << "  ";

        for (int file = 0; file < 8; ++file) {
            Square square = makeSquare(file, rank);

            Piece piece;

            if (pos.pieceAt(square, piece)) {
                char c = symbols[static_cast<int>(piece.type)];

                if (piece.colour == Colour::Black) {
                    c = static_cast<char>(std::tolower(c));
                }

                std::cout << c;
            } else {
                std::cout << '.';
            }

            std::cout << ' ';
        }

        std::cout << '\n';
    }

    std::cout << "\n   a b c d e f g h\n\n";
    std::cout << "Turn: " << (pos.sideToMove == Colour::White ? "White" : "Black")<< '\n';
    std::cout << "FEN: " << toFen(pos) << '\n';
}

static void generatePawnMoves(const Position& pos, MoveList& moves) {
    const Colour us   = pos.sideToMove;
    const Colour them = opposite(us);

    Bitboard pawns = pos.getPieces(us, PieceType::Pawn);

    // const Bitboard ownOccupancy =   pos.occupancy(us);
    const Bitboard enemyOccupancy = pos.occupancy(them);

    const int direction = us == Colour::White ? 8 : -8;

    const int startingRank  = us == Colour::White ? 1 : 6;
    const int promotionRank = us == Colour::White ? 7 : 0;

    const Bitboard enemyKing = pos.getPieces(them, PieceType::King);

    while (pawns) {
        Square from = popLSB(pawns);

        const int rank = rankOf(from);

        // forward movement
        int oneStep = static_cast<int>(from) + direction;

        if (oneStep >= 0 && oneStep < 64) {
            Square to = static_cast<Square>(oneStep);

            if (!pos.occupied(to)) {
                if (rankOf(to) == promotionRank) {
                    for (PieceType promotion : { PieceType::Knight, PieceType::Bishop, PieceType::Rook, PieceType::Queen }) {
                        moves.push(Move::create(from, to, promotion));
                    }
                } else {
                    moves.push(Move::create(from, to));

                    if (rank == startingRank) {
                        int twoStep = oneStep + direction;

                        Square doubleTo = static_cast<Square>(twoStep);

                        if (!pos.occupied(doubleTo)) {
                            moves.push(Move::create(from, doubleTo));
                        }
                    }
                }
            }
        }

        // captures
        Bitboard attacks = Attacks::pawn(us, from);

        Bitboard targets = attacks & enemyOccupancy & ~enemyKing;

        while (targets) {
            Square to = popLSB(targets);

            if (rankOf(to) == promotionRank) {
                for (PieceType promotion : { PieceType::Knight, PieceType::Bishop, PieceType::Rook, PieceType::Queen }) {
                    moves.push(Move::create(from, to, promotion));
                }
            } else {
                moves.push(Move::create(from, to));
            }
        }

        // en passant
        if (pos.enPassant != NO_SQUARE && (attacks & bit(pos.enPassant)) && (pos.getPieces(them, PieceType::Pawn) & bit(static_cast<Square>(static_cast<int>(pos.enPassant) + (us == Colour::White ? -8 : 8))))) {
            moves.push(Move::create(from, pos.enPassant));
        }
    }
}

static void generateLeaperMoves(const Position& pos, MoveList& moves, PieceType type) {
    const Colour us   = pos.sideToMove;
    const Colour them = opposite(us);

    Bitboard pieces = pos.getPieces(us, type);

    const Bitboard ownOccupancy = pos.occupancy(us);

    const Bitboard enemyKing = pos.getPieces(them, PieceType::King);

    while (pieces) {
        Square from = popLSB(pieces);

        Bitboard attacks = Attacks::from(type, us, from, pos.occupancy());

        attacks &= ~ownOccupancy;
        attacks &= ~enemyKing;

        while (attacks) {
            Square to = popLSB(attacks);
            moves.push(Move::create(from, to));
        }
    }
}

static void generateSlidingMoves(const Position& pos, MoveList& moves, PieceType type) {
    const Colour us   = pos.sideToMove;
    const Colour them = opposite(us);

    Bitboard pieces = pos.getPieces(us, type);

    const Bitboard ownOccupancy = pos.occupancy(us);

    const Bitboard enemyKing = pos.getPieces(them, PieceType::King);

    const Bitboard occupied = pos.occupancy();

    while (pieces) {
        Square from = popLSB(pieces);

        Bitboard attacks = Attacks::from(type, us, from, occupied);

        attacks &= ~ownOccupancy;
        attacks &= ~enemyKing;

        while (attacks) {
            Square to = popLSB(attacks);
            moves.push(Move::create(from, to));
        }
    }
}

static void generateCastlingMoves(const Position& pos, MoveList& moves) {
    const Colour us   = pos.sideToMove;
    const Colour them = opposite(us);

    const Square kingSquare = us == Colour::White ? 4 : 60;

    if (!(pos.getPieces(us, PieceType::King) & bit(kingSquare))) {
        return;
    }

    if (isSquareAttacked(pos, kingSquare, them)) {
        return;
    }

    const Bitboard rooks = pos.getPieces(us, PieceType::Rook);

    if (us == Colour::White) {
        // wk: e1 -> g1
        if ((pos.castlingRights & 1) &&
            (rooks & bit(7)) &&
            !pos.occupied(5) &&
            !pos.occupied(6) &&
            !isSquareAttacked(pos, 5, them) &&
            !isSquareAttacked(pos, 6, them)) {

            moves.push(Move::create(4, 6));
        }

        // wq: e1 -> c1
        if ((pos.castlingRights & 2) &&
            (rooks & bit(0)) &&
            !pos.occupied(1) &&
            !pos.occupied(2) &&
            !pos.occupied(3) &&
            !isSquareAttacked(pos, 3, them) &&
            !isSquareAttacked(pos, 2, them)) {

            moves.push(Move::create(4, 2));
        }
    } else {
        // bk: e8 -> g8
        if ((pos.castlingRights & 4) &&
            (rooks & bit(63)) &&
            !pos.occupied(61) &&
            !pos.occupied(62) &&
            !isSquareAttacked(pos, 61, them) &&
            !isSquareAttacked(pos, 62, them)) {

            moves.push(Move::create(60, 62));
        }

        // bq: e8 -> c8
        if ((pos.castlingRights & 8) &&
            (rooks & bit(56)) &&
            !pos.occupied(57) &&
            !pos.occupied(58) &&
            !pos.occupied(59) &&
            !isSquareAttacked(pos, 59, them) &&
            !isSquareAttacked(pos, 58, them)) {

            moves.push(Move::create(60, 58));
        }
    }
}

void generatePseudoLegalMoves(const Position& pos, MoveList& moves) {
    moves.size = 0;

    generatePawnMoves    (pos, moves);
    generateLeaperMoves  (pos, moves, PieceType::Knight);
    generateSlidingMoves (pos, moves, PieceType::Bishop);
    generateSlidingMoves (pos, moves, PieceType::Rook);
    generateSlidingMoves (pos, moves, PieceType::Queen);
    generateLeaperMoves  (pos, moves, PieceType::King);
    generateCastlingMoves(pos, moves);
}

std::string moveToUci(Move move) {
    std::string result;

    result += static_cast<char>('a' + fileOf(move.from()));
    result += static_cast<char>('1' + rankOf(move.from()));

    result += static_cast<char>('a' + fileOf(move.to()));
    result += static_cast<char>('1' + rankOf(move.to()));

    if (move.isPromotion()) {
        constexpr char promotionChars[] = " nbrqk";
        result += promotionChars[static_cast<int>(move.promotion())];
    }

    return result;
}

bool isSquareAttacked(const Position& pos, Square square, Colour by) {
    const Bitboard occupied = pos.occupancy();

    if (Attacks::pawn(opposite(by), square) &
        pos.getPieces(by, PieceType::Pawn)) {
        return true;
    }

    if (Attacks::knight(square) & pos.getPieces(by, PieceType::Knight)) {
        return true;
    }

    if (Attacks::king(square) & pos.getPieces(by, PieceType::King)) {
        return true;
    }

    if (Attacks::bishop(square, occupied) & (pos.getPieces(by, PieceType::Bishop) | pos.getPieces(by, PieceType::Queen))) {
        return true;
    }

    if (Attacks::rook(square, occupied) & (pos.getPieces(by, PieceType::Rook) | pos.getPieces(by, PieceType::Queen))) {
        return true;
    }

    return false;
}

bool inCheck(const Position& pos, Colour color) {
    Bitboard king = pos.getPieces(color, PieceType::King);
    if (!king) {
        return false;
    }

    Square square = static_cast<Square>(std::countr_zero(king));

    return isSquareAttacked(pos, square, opposite(color));
}

Undo makeMove(Position& pos, Move move) {
    const Square from = move.from();
    const Square to   = move.to();

    Piece movingPiece{};

    if (!pos.pieceAt(from, movingPiece)) {
        throw std::invalid_argument("No piece on move origin");
    }

    const Colour us   = pos.sideToMove;
    const Colour them = opposite(us);

    Undo undo{};

    undo.castlingRights = pos.castlingRights;
    undo.enPassant      = pos.enPassant;
    undo.halfmoveClock  = pos.halfmoveClock;
    undo.fullmoveNumber = pos.fullmoveNumber;
    undo.sideToMove     = pos.sideToMove;
    undo.hash           = pos.hash;

    pos.hash ^= Zobrist::castlingKey(pos.castlingRights);
    pos.hash ^= Zobrist::enPassantKey(pos.enPassant);

    Square capturedSquare = to;
    Piece captured{};

    if (movingPiece.type == PieceType::Pawn && to == pos.enPassant && !pos.occupied(to)) {
        capturedSquare = static_cast<Square>(static_cast<int>(to) + (us == Colour::White ? -8 : 8));
    }

    if (pos.pieceAt(capturedSquare, captured)) {
        undo.capturedPiece = captured.type;
        undo.capturedSquare = capturedSquare;

        pos.pieces[pieceIndex(them, captured.type)] &= ~bit(capturedSquare);

        pos.hash ^= Zobrist::pieceKey(them, captured.type, capturedSquare);
    }

    pos.pieces[pieceIndex(us, movingPiece.type)] &= ~bit(from);

    pos.hash ^= Zobrist::pieceKey(us, movingPiece.type, from);

    PieceType placedType = move.isPromotion() ? move.promotion() : movingPiece.type;

    pos.pieces[pieceIndex(us, placedType)] |= bit(to);

    pos.hash ^= Zobrist::pieceKey(us, placedType, to);

    if (movingPiece.type == PieceType::King &&
        std::abs(static_cast<int>(to) - static_cast<int>(from)) == 2) {

        Square rookFrom;
        Square rookTo;

        if (to > from) {
            rookFrom = static_cast<Square>(from + 3);
            rookTo = static_cast<Square>(from + 1);
        } else {
            rookFrom = static_cast<Square>(from - 4);
            rookTo = static_cast<Square>(from - 1);
        }

        pos.pieces[pieceIndex(us, PieceType::Rook)] &= ~bit(rookFrom);
        pos.pieces[pieceIndex(us, PieceType::Rook)] |= bit(rookTo);

        pos.hash ^= Zobrist::pieceKey(us, PieceType::Rook, rookFrom);
        pos.hash ^= Zobrist::pieceKey(us, PieceType::Rook, rookTo);
    }

    if (movingPiece.type == PieceType::King) {
        pos.castlingRights &= us == Colour::White ? static_cast<uint8_t>(~3u) : static_cast<uint8_t>(~12u);
    }

    auto removeRookRight = [&](Square square) {
        switch (square) {
            case 0:  pos.castlingRights &= ~uint8_t(2); break; // a1
            case 7:  pos.castlingRights &= ~uint8_t(1); break; // h1
            case 56: pos.castlingRights &= ~uint8_t(8); break; // a8
            case 63: pos.castlingRights &= ~uint8_t(4); break; // h8
            default: break;
        }
    };

    if (movingPiece.type == PieceType::Rook) {
        removeRookRight(from);
    }

    if (undo.capturedPiece == PieceType::Rook) {
        removeRookRight(capturedSquare);
    }

    pos.enPassant = NO_SQUARE;

    if (movingPiece.type == PieceType::Pawn && std::abs(static_cast<int>(to) - static_cast<int>(from)) == 16) {
        pos.enPassant = static_cast<Square>((static_cast<int>(from) + static_cast<int>(to)) / 2);
    }

    if (movingPiece.type == PieceType::Pawn ||
        undo.capturedPiece != PieceType::None) {
        pos.halfmoveClock = 0;
    } else if (pos.halfmoveClock != UINT16_MAX) {
        ++pos.halfmoveClock;
    }

    if (us == Colour::Black) {
        ++pos.fullmoveNumber;
    }

    pos.sideToMove = them;

    pos.hash ^= Zobrist::castlingKey(pos.castlingRights);
    pos.hash ^= Zobrist::enPassantKey(pos.enPassant);
    pos.hash ^= Zobrist::sideKey();

    return undo;
}

void unmakeMove(Position& pos, Move move, const Undo& undo) {
    const Square from = move.from();
    const Square to = move.to();

    const Colour us   = undo.sideToMove;
    const Colour them = opposite(us);

    PieceType movingType;

    if (move.isPromotion()) {
        movingType = PieceType::Pawn;
    } else {
        Piece piece{};

        if (!pos.pieceAt(to, piece)) {
            throw std::logic_error("Missing piece during unmake.");
        }

        movingType = piece.type;
    }

    const PieceType placedType = move.isPromotion() ? move.promotion() : movingType;

    pos.pieces[pieceIndex(us, placedType)] &= ~bit(to);

    pos.pieces[pieceIndex(us, movingType)] |= bit(from);

    if (undo.capturedPiece != PieceType::None) {
        pos.pieces[pieceIndex(them, undo.capturedPiece)] |= bit(undo.capturedSquare);
    }

    if (movingType == PieceType::King &&
        std::abs(static_cast<int>(to) - static_cast<int>(from)) == 2) {

        Square rookFrom;
        Square rookTo;

        if (to > from) {
            rookFrom = static_cast<Square>(from + 1);
            rookTo = static_cast<Square>(from + 3);
        } else {
            rookFrom = static_cast<Square>(from - 1);
            rookTo = static_cast<Square>(from - 4);
        }

        pos.pieces[pieceIndex(us, PieceType::Rook)] &= ~bit(rookFrom);

        pos.pieces[pieceIndex(us, PieceType::Rook)] |= bit(rookTo);
    }

    pos.castlingRights = undo.castlingRights;
    pos.enPassant      = undo.enPassant;
    pos.halfmoveClock  = undo.halfmoveClock;
    pos.fullmoveNumber = undo.fullmoveNumber;
    pos.sideToMove     = undo.sideToMove;
    pos.hash           = undo.hash;
}

void generateLegalMoves(const Position& pos, MoveList& moves) {
    MoveList pseudoLegal;
    generatePseudoLegalMoves(pos, pseudoLegal);

    moves.size = 0;

    Position working = pos;
    const Colour us = pos.sideToMove;

    for (const Move& move : pseudoLegal) {
        Undo undo = makeMove(working, move);

        bool legal = !inCheck(working, us);

        unmakeMove(working, move, undo);

        if (legal) {
            moves.push(move);
        }
    }
}

} // namespace athena