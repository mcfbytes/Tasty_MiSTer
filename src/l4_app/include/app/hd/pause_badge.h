// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/hd/hd_osd_status.h"
#include "cores/pause_on_osd.h"
#include "proto/item.h"
#include "proto/item_probe.h"
#include "proto/status_word.h"

namespace mister::app::hd {

[[nodiscard]] constexpr HdOsdStatus::Badge pause_badge(
    std::optional<proto::ItemProbe> probe,
    cores::PauseOnOsd rule,
    const proto::StatusWord& status,
    proto::Visibility row,
    bool core_sees_osd
) noexcept {
    if (!core_sees_osd)
        return HdOsdStatus::Badge::Unknown;
    switch (rule) {
        case cores::PauseOnOsd::Always:
            return HdOsdStatus::Badge::Paused;
        case cores::PauseOnOsd::Option: {
            if (!probe)
                return HdOsdStatus::Badge::Unknown;
            if (row.disabled)
                return HdOsdStatus::Badge::Running;
            const bool on = status.field(probe->bits) == probe->active;
            return on ? HdOsdStatus::Badge::Paused : HdOsdStatus::Badge::Running;
        }
    }
    return HdOsdStatus::Badge::Unknown;
}

}
