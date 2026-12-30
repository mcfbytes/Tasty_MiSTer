// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/ini_problems.h"
#include "infra/seat.h"
#include "ui/status_panes/pane_unit.h"
#include "ui/status_panes/status_pane_of.h"
#include "ui/status_panes/status_pane_parts.h"

namespace mister::ui {

struct HdPlanInputs;

enum class IniItem : std::uint8_t { List, Unreadable, Error, Finding, Dropped };

class IniProblemsPane final : public StatusPaneOf<IniItem> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit IniProblemsPane(const HdPlanInputs& in);

private:
    [[nodiscard]] static Layout layout_();
    [[nodiscard]] bool do_shown(
        const StatusPaneParts& parts,
        IniItem item,
        PaneUnit unit,
        const PageView& at
    ) const override;
    [[nodiscard]] Line do_line(
        const StatusPaneParts& parts,
        IniItem item,
        PaneUnit unit,
        const PageView& at
    ) const override;

    [[nodiscard]] const app::IniProblems* ini_problems_(const PageView& at) const;
};

}
