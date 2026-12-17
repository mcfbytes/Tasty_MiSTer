// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>

#include "ui/hd_plan.h"
#include "ui/status_pane.h"

namespace mister::ui {

struct HdPlanInputs;

[[nodiscard]] std::unique_ptr<IHdPlan> make_status_pane(const HdPlanInputs& in, StatusPane pane);

}
