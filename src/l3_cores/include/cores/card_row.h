// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>
#include <string_view>

#include "cores/types.h"
#include "infra/opt_ref.h"
#include "proto/reset_edge.h"
#include "proto/types.h"

namespace mister::cores {

struct CardRow {
    enum class Act : std::uint8_t { New, Eject };

    proto::StatusBit bit{};
    Act act = Act::New;
    IoIndex slot{};

    proto::FileSize bytes{};
    std::string_view extension{};
    std::string_view base{};

    [[nodiscard]] constexpr bool whole() const noexcept {
        const bool names = !bytes.empty() && !extension.empty() && !base.empty();
        const bool none = bytes.empty() && extension.empty() && base.empty();
        return act == Act::New ? names : none;
    }
};

[[nodiscard]] constexpr infra::OptRef<const CardRow> card_row_of(
    std::span<const CardRow> rows,
    const proto::ResetEdge& edge
) noexcept {
    if (edge.source != proto::ResetSource::OsdToggle || edge.ex)
        return {};
    for (const CardRow& row : rows)
        if (row.bit == edge.bit)
            return infra::OptRef<const CardRow>{row};
    return {};
}

}
