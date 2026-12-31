// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "infra/seat.h"
#include "ui/page_call.h"
#include "ui/transition.h"

namespace mister::ui {

enum class NoticePlace : std::uint8_t { Over, Instead };

struct StillRunningNotice {
    TASTY_SEAT_RESIDENT(Ui);
    std::string_view path{};
    NoticePlace place = NoticePlace::Over;

    [[nodiscard]] std::optional<Transition> open(PageCall& at) const;
};

}
