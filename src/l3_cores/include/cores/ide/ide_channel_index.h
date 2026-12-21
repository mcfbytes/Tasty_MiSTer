// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "cores/ide/ide_channel_row.h"
#include "infra/opt_ref.h"

namespace mister::cores::ide {

struct IdeChannelIndex {
    std::uint8_t v = 0;

    static constexpr std::size_t kCount = 2;

    [[nodiscard]] constexpr bool declared_in(
        std::span<const IdeChannelRow> channels
    ) const noexcept {
        return v < channels.size();
    }

    [[nodiscard]] constexpr infra::OptRef<const IdeChannelRow> row_in(
        std::span<const IdeChannelRow> channels
    ) const noexcept {
        if (!declared_in(channels))
            return {};
        return infra::OptRef<const IdeChannelRow>{channels[v]};
    }

    [[nodiscard]] constexpr IdeChannelIndex next() const noexcept {
        return IdeChannelIndex{static_cast<std::uint8_t>((v + 1u) % kCount)};
    }

    friend constexpr bool operator==(IdeChannelIndex, IdeChannelIndex) = default;
};

}
