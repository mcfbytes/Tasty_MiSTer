// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"
#include "ui/ask_id.h"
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
    Transition open(proto::BindGeneration asked_under, PageCall& at);

    [[nodiscard]] std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at);

    infra::Tally refusals() const noexcept {
        TASTY_SEAT_BODY(ResetEntry);
        return refusals_;
    }

private:
    Transition on_confirm(RowIndex choice, PageCall& at) override;

    proto::BindGeneration asked_under_{};
    AskId asked_{};
    infra::Tally refusals_{};
};

}
