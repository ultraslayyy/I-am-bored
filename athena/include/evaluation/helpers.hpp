#pragma once

#include "evaluation.hpp"

namespace athena::Evaluation {

constexpr Bitboard fileMask(int file);
constexpr Bitboard adjacentFilesMask(int file);

int gamePhase(const Position& position);
int interpolate(Score score, int phase);

} // namespace athena::Evaluation

#include "helpers.inl"