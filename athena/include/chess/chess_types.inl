#pragma once

#include "chess_types.hpp"

namespace athena {

constexpr Move Move::create(Square from, Square to, PieceType promotion) {
    uint16_t promo = promotion == PieceType::None ? 0 : static_cast<uint16_t>(promotion);
    return {static_cast<uint16_t>(from | (to << 6) | (promo << 12))};
}

constexpr Square Move::from() const {
    return data & 0x3F;
}

constexpr Square Move::to() const {
    return (data >> 6) & 0x3F;
}

constexpr PieceType Move::promotion() const {
    uint8_t value = (data >> 12) & 0x7;
    return value == 0 ? PieceType::None : static_cast<PieceType>(value);
}

constexpr bool Move::isPromotion() const {
    return promotion() != PieceType::None;
}

} // namespace athena