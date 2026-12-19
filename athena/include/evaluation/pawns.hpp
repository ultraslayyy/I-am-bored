#pragma once

#include "evaluation.hpp"

namespace athena::Evaluation {

constexpr Bitboard passedPawnMask(Colour colour, Square square);

Score evaluatePawnStructure(const Position& position);

} // namespace athena::Evaluation

#include "pawns.inl"