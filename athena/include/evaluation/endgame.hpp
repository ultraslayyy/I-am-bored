#pragma once

#include "chess/chess_types.hpp"
#include "evaluation.hpp"

namespace athena::Evaluation {

Score evaluatePassedPawnEndgame(const Position& position);

} // namespace athena::Evaluation