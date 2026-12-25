// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"
#include "ui/confirm_host.h"
#include "ui/page.h"
#include "ui/page_launches.h"

namespace mister::app {
class UiRequestRing;
}

namespace mister::ui {

struct PageContext;

class ResetEntry final : private IConfirmHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    void bind(PageContext& ctx) noexcept;

    Transition open(proto::BindGeneration asked_under);

    infra::Tally refusals() const noexcept {
        TASTY_SEAT_BODY(ResetEntry);
        return refusals_;
    }

private:
    Transition on_confirm(RowIndex choice) override;

    proto::BindGeneration asked_under_{};
    infra::Tally refusals_{};
    infra::OptRef<PageLaunches> launches_{};
    infra::OptRef<app::UiRequestRing> asks_{};
};

}
