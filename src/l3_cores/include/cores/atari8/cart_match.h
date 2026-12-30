// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "cores/atari8/cart_form.h"
#include "cores/atari8/cart_layout.h"
#include "cores/atari8/cart_mode.h"
#include "cores/atari8/cart_row.h"
#include "cores/atari8/cart_type.h"
#include "proto/types.h"

namespace mister::cores::atari8 {

struct CartMatch {
    CartMode mode{};
    CartType type{};
    CartLayout layout = CartLayout::Plain;
    std::string_view label{};

    [[nodiscard]] static constexpr CartMatch of(const CartRow& row) noexcept {
        return CartMatch{
            .mode = row.mode,
            .type = row.type,
            .layout = row.layout,
            .label = row.label
        };
    }

    friend constexpr bool operator==(const CartMatch&, const CartMatch&) = default;
};

inline constexpr proto::FileSize kStackableFirstCart{0x10'0000};

inline constexpr proto::FileSize kCorinaEepromSpace{0x8'0000};

[[nodiscard]] constexpr proto::FileSize image_bytes(
    const CartMatch& m,
    CartForm form,
    proto::FileSize size
) noexcept {
    const proto::FileSize body = form == CartForm::Car ? size.after_header(kCarHeaderBytes) : size;
    return m.layout == CartLayout::Corina ? body + kCorinaEepromSpace : body;
}

}
