// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "reactor/cause_set.h"

namespace mister::reactor {

class CauseDecode {
public:
    [[nodiscard]] static constexpr CauseDecode idle() noexcept {
        return CauseDecode{Cause::None, false};
    }

    [[nodiscard]] static constexpr CauseDecode refused() noexcept {
        return CauseDecode{Cause::None, true};
    }

    [[nodiscard]] static constexpr CauseDecode of(Cause c) noexcept {
        return CauseDecode{c, false};
    }

    [[nodiscard]] constexpr Cause cause() const noexcept { return cause_; }

    [[nodiscard]] constexpr bool is_refused() const noexcept { return refused_; }

    friend constexpr bool operator==(CauseDecode, CauseDecode) = default;

private:
    constexpr CauseDecode(Cause c, bool refused) noexcept : cause_(c), refused_(refused) {}

    Cause cause_;
    bool refused_;
};

namespace cause_word {
inline constexpr std::uint32_t kPayload = 0x0000'FFFFu;
inline constexpr std::uint32_t kBlk = 1u << 16;
inline constexpr std::uint32_t kFifo = 1u << 17;
inline constexpr std::uint32_t kRing = 1u << 18;
inline constexpr std::uint32_t kTick = 1u << 19;
inline constexpr std::uint32_t kClasses = kBlk | kFifo | kRing | kTick;

inline constexpr std::uint32_t kReserved = ~(kPayload | kClasses);
}

constexpr CauseDecode decode_cause_checked(std::uint32_t word) noexcept {
    if ((word & cause_word::kReserved) != 0u)
        return CauseDecode::refused();
    const std::uint32_t classes = word & cause_word::kClasses;
    if (classes == 0u) {
        return (word & cause_word::kPayload) != 0u ? CauseDecode::refused() : CauseDecode::idle();
    }
    if ((classes & (classes - 1u)) != 0u)
        return CauseDecode::refused();
    if (classes == cause_word::kFifo)
        return CauseDecode::of(Cause::Fifo);
    if (classes == cause_word::kBlk)
        return CauseDecode::of(Cause::Blk);
    if (classes == cause_word::kRing)
        return CauseDecode::of(Cause::Ring);
    return CauseDecode::of(Cause::CoreTick);
}

constexpr Cause decode_cause(std::uint32_t word) noexcept {
    return decode_cause_checked(word).cause();
}

}
