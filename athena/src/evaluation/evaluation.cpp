#include "evaluation/bishops.hpp"
#include "evaluation/endgame.hpp"
#include "evaluation/evaluation.hpp"
#include "evaluation/helpers.hpp"
#include "evaluation/king.hpp"
#include "evaluation/material.hpp"
#include "evaluation/mobility.hpp"
#include "evaluation/pawns.hpp"
#include "evaluation/pst.hpp"
#include "evaluation/rooks.hpp"

namespace athena::Evaluation {

int evaluate(const Position& position) {
    Score score{};

    score += evaluateMaterial(position);
    score += evaluatePieceSquareTables(position);
    score += evaluatePawnStructure(position);
    score += evaluatePassedPawnEndgame(position);
    score += evaluateBishopPair(position);
    score += evaluateMobility(position);
    score += evaluateRookFiles(position);
    score += evaluateKingSafety(position);

    int phase = gamePhase(position);

    return interpolate(score, phase);
}

} // namespace athena::Evaluate