// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string_view>

#include "app/hd/hd_osd_ask.h"
#include "infra/seat.h"
#include "ui/footnote.h"
#include "ui/front_end_background.h"

namespace mister::ui {

struct PageCall;
struct PageView;

class FrontEndBgDoor {
    TASTY_SEAT_RESIDENT(Ui);

public:
    [[nodiscard]] std::optional<FrontEndBgOffer> offer(const PageView& at) const noexcept;

    [[nodiscard]] std::string_view why(const PageView& at) const noexcept;

    [[nodiscard]] app::hd::FrontEndBg chosen(const PageView& at) const noexcept;

    [[nodiscard]] Footnote footnote(const PageView& at) const;

    bool choose(app::hd::FrontEndBg mode, PageCall& at) noexcept;
};

}
