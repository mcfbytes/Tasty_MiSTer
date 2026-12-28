// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "cores/minimig/a2065_command.h"
#include "svc/nic_slot_word.h"

namespace mister::cores::minimig {

struct A2065InterruptSlot {
    bool raised = false;

    std::optional<A2065CommandSeq> consumed{};

    [[nodiscard]] static constexpr A2065InterruptSlot of(svc::NicSlotWord w) noexcept {
        A2065InterruptSlot out{.raised = (w.v & kLine) != 0};
        if ((w.v & kIndexValid) != 0) {
            out.consumed = A2065CommandSeq{static_cast<std::uint32_t>(w.v >> kIndexShift)};
        }
        return out;
    }

    [[nodiscard]] constexpr svc::NicSlotWord word() const noexcept {
        const std::uint64_t line = raised ? kLine : 0;
        if (!consumed)
            return svc::NicSlotWord{line};
        return svc::NicSlotWord{line | kIndexValid | (std::uint64_t{consumed->v} << kIndexShift)};
    }

    friend constexpr bool operator==(const A2065InterruptSlot&, const A2065InterruptSlot&) =
        default;

private:
    static constexpr std::uint64_t kLine = 1u << 0;
    static constexpr std::uint64_t kIndexValid = 1u << 1;
    static constexpr unsigned kIndexShift = 32;
};

}
