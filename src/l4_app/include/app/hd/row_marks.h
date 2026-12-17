// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/enum_set.h"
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
        r.set_.insert(m);
        return r;
    }

    [[nodiscard]] constexpr bool has(Mark m) const noexcept { return set_.contains(m); }

    [[nodiscard]] constexpr bool empty() const noexcept { return set_.is_empty(); }

    friend constexpr bool operator==(RowMarks, RowMarks) = default;

private:
    infra::EnumSet<Mark> set_{};
};

static_assert(sizeof(RowMarks) == 1, "one bit per mark in a byte");

}
