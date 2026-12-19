#pragma once

#include "evaluation.hpp"

namespace athena::Evaluation {

constexpr Score& Score::operator+=(Score other) {
    mg += other.mg;
    eg += other.eg;
    return *this;
}

} // namespace athena::Evaluation