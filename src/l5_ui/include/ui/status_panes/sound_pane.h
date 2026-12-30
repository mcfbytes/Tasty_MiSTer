// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/seat.h"
#include "ui/status_panes/pane_unit.h"
#include "ui/status_panes/status_pane_of.h"
#include "ui/status_panes/status_pane_parts.h"

namespace mister::ui {

struct HdPlanInputs;

enum class SndItem : std::uint8_t { Rate, Volume, Core, Mute, Filter };

class SoundPane final : public StatusPaneOf<SndItem> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit SoundPane(const HdPlanInputs& in);

private:
    [[nodiscard]] static Layout layout_();
    [[nodiscard]] bool do_shown(
        const StatusPaneParts&,
        SndItem,
        PaneUnit,
        const PageView& at
    ) const override;
    [[nodiscard]] Line do_line(
        const StatusPaneParts& parts,
        SndItem item,
        PaneUnit,
        const PageView& at
    ) const override;
};

}
