// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/seat.h"
#include "ui/status_panes/pane_unit.h"
#include "ui/status_panes/status_pane_of.h"
#include "ui/status_panes/status_pane_parts.h"

namespace mister::ui {

struct HdPlanInputs;

enum class SysItem : std::uint8_t {
    Firmware,
    Board,
    Linux,
    Kernel,
    RealTime,
    Sdram,
    Uptime,
    CpuLoad,
    CpuSpeed,
    Memory,
    FirmwareMemory,
};

class SystemPane final : public StatusPaneOf<SysItem> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit SystemPane(const HdPlanInputs& in);

private:
    [[nodiscard]] static Layout layout_();
    [[nodiscard]] bool do_shown(
        const StatusPaneParts& parts,
        SysItem item,
        PaneUnit unit,
        const PageView& at
    ) const override;
    [[nodiscard]] Line do_line(
        const StatusPaneParts& parts,
        SysItem item,
        PaneUnit unit,
        const PageView& at
    ) const override;
};

}
