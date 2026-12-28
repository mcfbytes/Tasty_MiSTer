// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/front_end_console_flag.h"

#include "app/front_end_status.h"
#include "infra/prelude.h"
#include "proto/link_op.h"

namespace mister::ui {

using namespace mister;

void FrontEndConsoleFlag::round(
    const StatusView& status,
    Screen screen,
    app::LinkTxChannel<SeatTag::Ui>& tx
) noexcept {
    TASTY_SEAT_BODY(FrontEndConsoleFlag);
    if (!screen.front_end) {
        console_.reset();
        return;
    }
    if (console_ != screen.console) {
        console_ = screen.console;
        settled_ = false;
        waited_.reset();
    }

    if (settled_)
        return;
    const proto::FieldValue wanted = screen.console ? app::kFrontEndConsoleShown
                                                    : proto::FieldValue{};
    if (status.field(app::kFrontEndConsoleField) == wanted) {
        settled_ = true;
        return;
    }
    if (waited_) {
        waited_->add();
        if (!waited_->reached(kAckRounds))
            return;
    }
    if (!tx.push(
            proto::LinkOp::WriteStatus{.field = app::kFrontEndConsoleField, .value = wanted}
        )) {
        waited_.reset();
        refusals_.add();
        return;
    }
    waited_ = infra::Tally{};
}

}
