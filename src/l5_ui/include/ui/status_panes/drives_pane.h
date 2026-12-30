// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/seat.h"
#include "ui/status_panes/pane_unit.h"
#include "ui/status_panes/status_pane_of.h"
#include "ui/status_panes/status_pane_parts.h"

namespace mister::ui {

struct HdPlanInputs;

enum class DrvItem : std::uint8_t {
    Root,
    Fallback,
    CardHeader,
    CardSize,
    CardName,
    CardMaker,
    MountHeader,
    Device,
    MountedAt,
    Format,
    Size,
    Free,
    Games,
};

class DrivesPane final : public StatusPaneOf<DrvItem> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit DrivesPane(const HdPlanInputs& in);

private:
    [[nodiscard]] static Layout layout_();
    [[nodiscard]] bool do_shown(
        const StatusPaneParts& parts,
        DrvItem item,
        PaneUnit unit,
        const PageView& at
    ) const override;
    [[nodiscard]] Line do_line(
        const StatusPaneParts& parts,
        DrvItem item,
        PaneUnit unit,
        const PageView& at
    ) const override;
};

}
