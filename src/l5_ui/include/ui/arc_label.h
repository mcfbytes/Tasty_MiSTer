// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <string_view>

#include "infra/fixed_str.h"
#include "infra/seat.h"

namespace mister::ui {

class ArcRatios {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Views {
        std::string_view arc[2];
    };

    explicit ArcRatios(const std::string_view (&configured)[2]) noexcept {
        (void)own_[0].assign(configured[0]);
        (void)own_[1].assign(configured[1]);
    }

    [[nodiscard]] Views views() const noexcept { return {{own_[0].view(), own_[1].view()}}; }

private:
    infra::FixedStr<17, infra::StrFit::Clip> own_[2]{};
};

[[nodiscard]] std::string resolve_arc(std::string_view label, const std::string_view (&arc)[2]);

}
