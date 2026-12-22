// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "hal/pad_entries.h"
#include "proto/link/pad_levels.h"
#include "proto/pad_word.h"
#include "proto/ps2_frame.h"
#include "proto/uio_opcodes.h"

namespace mister::proto::link {

class PadMouseStores {
public:
    struct Words {
        PadWord ext{};
        PadWord packet{};
        friend constexpr bool operator==(Words, Words) = default;
    };

    static constexpr PadLevels::Reg kExtReg{UioOp::Mouse, 1};
    static constexpr PadLevels::Reg kPacketReg{UioOp::Mouse, 0};

    static constexpr hal::PadEntries kEntries{2};

    PadMouseStores() = default;

    [[nodiscard]] static std::optional<PadMouseStores> of(const Ps2Frame& f) noexcept;

    [[nodiscard]] static constexpr PadMouseStores of_words(Words words) noexcept {
        return PadMouseStores{words};
    }

    [[nodiscard]] constexpr PadWord ext() const noexcept { return words_.ext; }

    [[nodiscard]] constexpr PadWord packet() const noexcept { return words_.packet; }

    friend constexpr bool operator==(PadMouseStores, PadMouseStores) = default;

private:
    constexpr explicit PadMouseStores(Words words) noexcept : words_(words) {}

    Words words_{};
};

}
