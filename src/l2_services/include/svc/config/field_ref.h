// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>
#include <type_traits>
#include <variant>

#include "infra/message_sum.h"

namespace mister::svc {

enum class FieldArm : std::uint8_t {
    U8,
    I16,
    U16,
    I32,
    U32,
    F32,
    Flag,
    Text,
    Slots,
    List,
    kCount,
};

using FieldRef = std::variant<
    std::uint8_t*,
    std::int16_t*,
    std::uint16_t*,
    std::int32_t*,
    std::uint32_t*,
    float*,
    bool*,
    std::span<char>,
    std::span<char[256]>,
    std::span<std::uint32_t, 256>>;

using FieldView = std::variant<
    const std::uint8_t*,
    const std::int16_t*,
    const std::uint16_t*,
    const std::int32_t*,
    const std::uint32_t*,
    const float*,
    const bool*,
    std::span<const char>,
    std::span<const char[256]>,
    std::span<const std::uint32_t, 256>>;

static_assert(
    std::variant_size_v<FieldRef> == infra::ordinal(FieldArm::kCount)
        && std::variant_size_v<FieldView> == infra::ordinal(FieldArm::kCount),
    "FieldRef, FieldView: one FieldArm name per arm"
);
template <FieldArm A, class Ref, class View>
inline constexpr bool
    kFieldArmIs = std::is_same_v<std::variant_alternative_t<infra::ordinal(A), FieldRef>, Ref>
    && std::is_same_v<std::variant_alternative_t<infra::ordinal(A), FieldView>, View>;
static_assert(
    kFieldArmIs<FieldArm::U8, std::uint8_t*, const std::uint8_t*>
    && kFieldArmIs<FieldArm::I16, std::int16_t*, const std::int16_t*>
    && kFieldArmIs<FieldArm::U16, std::uint16_t*, const std::uint16_t*>
    && kFieldArmIs<FieldArm::I32, std::int32_t*, const std::int32_t*>
    && kFieldArmIs<FieldArm::U32, std::uint32_t*, const std::uint32_t*>
    && kFieldArmIs<FieldArm::F32, float*, const float*>
    && kFieldArmIs<FieldArm::Flag, bool*, const bool*>
    && kFieldArmIs<FieldArm::Text, std::span<char>, std::span<const char>>
    && kFieldArmIs<FieldArm::Slots, std::span<char[256]>, std::span<const char[256]>>
    && kFieldArmIs<
        FieldArm::List,
        std::span<std::uint32_t, 256>,
        std::span<const std::uint32_t, 256>>
);

}
