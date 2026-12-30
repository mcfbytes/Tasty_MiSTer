// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/seat.h"
#include "ui/status_panes/pane_unit.h"
#include "ui/status_panes/status_pane_of.h"
#include "ui/status_panes/status_pane_parts.h"

namespace mister::ui {

struct HdPlanInputs;

enum class VidItem : std::uint8_t {
    Core,
    Output,
    RateMatch,
    Display,
    Vrr,
    Hdr,
    Range,
    Direct,
    Filter,
    Transmitter,
};

class VideoOutputPane final : public StatusPaneOf<VidItem> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit VideoOutputPane(const HdPlanInputs& in);

private:
    [[nodiscard]] static Layout layout_();
    [[nodiscard]] bool do_shown(
        const StatusPaneParts&,
        VidItem,
        PaneUnit,
        const PageView& at
    ) const override;
    [[nodiscard]] Line do_line(
        const StatusPaneParts& parts,
        VidItem item,
        PaneUnit,
        const PageView& at
    ) const override;
};

}
