// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/seat.h"
#include "ui/status_panes/pane_unit.h"
#include "ui/status_panes/status_pane_of.h"
#include "ui/status_panes/status_pane_parts.h"

namespace mister::ui {

struct HdPlanInputs;

enum class LnkItem : std::uint8_t {
    State,
    StaleSteps,
    StartDrops,
    Abandons,
    RefusedEdges,
    RefusedSteps,
    BlockErrors,
    BlockExpired,
    StatusRefusals,
    OffLinkOps,
    RoundTiming,
    RingDrops,
    Deadlines,
    Heartbeat,
    SlowRounds,
};

class LinkHealthPane final : public StatusPaneOf<LnkItem> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit LinkHealthPane(const HdPlanInputs& in);

private:
    [[nodiscard]] static Layout layout_();
    [[nodiscard]] bool do_shown(
        const StatusPaneParts&,
        LnkItem,
        PaneUnit,
        const PageView& at
    ) const override;
    [[nodiscard]] Line do_line(
        const StatusPaneParts& parts,
        LnkItem item,
        PaneUnit,
        const PageView& at
    ) const override;
};

}
