// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "proto/types.h"

namespace mister::cores {

struct NicChoice {
    proto::FieldValue link{};
    proto::FieldValue suffix{};
    bool on = false;

    bool fitted = true;

    [[nodiscard]] constexpr bool same_card(const NicChoice& o) const noexcept {
        return link == o.link && suffix == o.suffix && fitted == o.fitted;
    }

    friend constexpr bool operator==(const NicChoice&, const NicChoice&) = default;
};

}
