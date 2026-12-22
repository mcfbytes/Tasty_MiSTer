// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "hal/pad_entries.h"
#include "proto/link/pad_levels.h"
#include "proto/pad_word.h"
#include "proto/ps2_frame.h"
#include "proto/uio_opcodes.h"

namespace mister::proto::link {

class PadKeyImage {
public:
    static constexpr PadLevels::Reg kReg{UioOp::Keyboard, 0};

    static constexpr hal::PadEntries kEntries{1};

    PadKeyImage() = default;

    [[nodiscard]] static std::optional<PadKeyImage> of(const Ps2Frame& f) noexcept;

    [[nodiscard]] static constexpr PadKeyImage of_word(PadWord word) noexcept {
        return PadKeyImage{word};
    }

    [[nodiscard]] constexpr PadWord word() const noexcept { return word_; }

    friend constexpr bool operator==(PadKeyImage, PadKeyImage) = default;

private:
    constexpr explicit PadKeyImage(PadWord word) noexcept : word_(word) {}

    PadWord word_{};
};

}
