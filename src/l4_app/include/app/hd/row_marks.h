// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/message_sum.h"

namespace mister::app::hd {

class RowMarks {
public:
    enum class Mark : std::uint8_t {
        Changed,
        ThisCore,
        Overridden,
        NextCore,
        Reboot,
        NotImplemented,
        NotSaved,
        Unsaved,
        kCount,
    };

    constexpr RowMarks() noexcept = default;

    [[nodiscard]] constexpr RowMarks with(Mark m) const noexcept {
        RowMarks r = *this;
        r.bits_ = static_cast<std::uint8_t>(r.bits_ | bit_(m));
        return r;
    }

    [[nodiscard]] constexpr bool has(Mark m) const noexcept { return (bits_ & bit_(m)) != 0; }

    [[nodiscard]] constexpr bool empty() const noexcept { return bits_ == 0; }

    friend constexpr bool operator==(RowMarks, RowMarks) = default;

private:
    [[nodiscard]] static constexpr std::uint8_t bit_(Mark m) noexcept {
        return static_cast<std::uint8_t>(1u << infra::ordinal(m));
    }

    std::uint8_t bits_ = 0;
};

static_assert(infra::ordinal(RowMarks::Mark::kCount) <= 8, "one bit per mark in a byte");

}
