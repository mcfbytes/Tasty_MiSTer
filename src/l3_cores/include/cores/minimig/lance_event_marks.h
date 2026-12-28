// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>

#include "cores/minimig/a2065_command.h"
#include "cores/minimig/lance_bits.h"
#include "cores/minimig/lance_word.h"
#include "infra/seat.h"

namespace mister::cores::minimig {

class LanceEventMarks {
    TASTY_SEAT_RESIDENT(Nic);

public:
    constexpr void raised(LanceWord bits, A2065CommandSeq at) noexcept {
        for (Mark& m : marks_)
            if (bits.intersects(m.bit))
                m.at = at;
    }

    [[nodiscard]] constexpr LanceWord settled(LanceWord acks, A2065CommandSeq at) const noexcept {
        LanceWord out = acks;
        for (const Mark& m : marks_)
            if (at.written_before(m.at))
                out = out.without(m.bit);
        return out;
    }

    [[nodiscard]] constexpr LanceWord watched() const noexcept {
        LanceWord all{};
        for (const Mark& m : marks_)
            all = all.with(m.bit);
        return all;
    }

private:
    struct Mark {
        LanceWord bit{};
        A2065CommandSeq at{};
    };

    std::array<Mark, 7> marks_{
        {{.bit = LanceBits::Csr0::kIdon},
         {.bit = LanceBits::Csr0::kTint},
         {.bit = LanceBits::Csr0::kRint},
         {.bit = LanceBits::Csr0::kMerr},
         {.bit = LanceBits::Csr0::kMiss},
         {.bit = LanceBits::Csr0::kCerr},
         {.bit = LanceBits::Csr0::kBabl}}
    };
};

static_assert(
    LanceEventMarks{}.watched() == LanceBits::Csr0::kAcks,
    "a bit a guest can acknowledge has no mark"
);

}
