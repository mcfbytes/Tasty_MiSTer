// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string_view>

#include "app/hd/hd_osd_ask.h"
#include "infra/seat.h"
#include "ui/footnote.h"
#include "ui/front_end_background.h"

namespace mister::ui {

struct PageContext;

class FrontEndBgDoor {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit FrontEndBgDoor(PageContext& ctx) noexcept : ctx_(ctx) {}

    [[nodiscard]] std::optional<FrontEndBgOffer> offer() const noexcept;

    [[nodiscard]] std::string_view why() const noexcept;

    [[nodiscard]] app::hd::FrontEndBg chosen() const noexcept;

    [[nodiscard]] Footnote footnote() const;

    bool choose(app::hd::FrontEndBg mode) noexcept;

private:
    PageContext& ctx_;
};

}
