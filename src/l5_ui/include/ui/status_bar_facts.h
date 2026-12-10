// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "app/hd/hd_status_slots.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "proto/types.h"

namespace mister::ui {

struct StatusBarFacts {
    bool splash = true;
    bool net_wired = false;
    bool net_wifi = false;
    bool bluetooth = false;
    proto::OsdMask sdram_cfg{};
    FixedStr<24, StrFit::Clip> clock{};

    app::hd::HdClockText hd_clock{};

    [[nodiscard]] constexpr std::string_view clock_hh_mm() const noexcept {
        constexpr std::string_view kTail = "HH:MM:SS";
        constexpr std::string_view kShown = "HH:MM";
        const std::string_view text = clock.view();
        if (text.size() < kTail.size())
            return {};
        return text.substr(text.size() - kTail.size(), kShown.size());
    }
};

}
