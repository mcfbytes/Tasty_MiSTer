// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>

#include "infra/affine.h"
#include "infra/byte_count.h"
#include "infra/seat.h"
#include "svc/nic_slot_word.h"

namespace mister::cores::mac {

using ::mister::infra::affine::operator*;

struct RingEtherCount {
    TASTY_SEAT_EXEMPT(component);
    static constexpr std::uint32_t kSlots = 8;

    std::uint32_t v = 0;

    [[nodiscard]] static constexpr RingEtherCount of(svc::NicSlotWord w) noexcept {
        return RingEtherCount{static_cast<std::uint32_t>(w.v)};
    }

    [[nodiscard]] constexpr svc::NicSlotWord word() const noexcept { return svc::NicSlotWord{v}; }

    [[nodiscard]] constexpr infra::ByteCount slot_lead(infra::ByteCount slot) const noexcept {
        return slot * std::size_t{v % kSlots};
    }

    [[nodiscard]] constexpr bool fills(RingEtherCount reader) const noexcept {
        return v - reader.v >= kSlots;
    }

    [[nodiscard]] constexpr bool overruns(RingEtherCount reader) const noexcept {
        return v - reader.v > kSlots;
    }

    constexpr RingEtherCount& operator++() noexcept {
        ++v;
        return *this;
    }

    friend constexpr bool operator==(RingEtherCount, RingEtherCount) = default;
};

}
