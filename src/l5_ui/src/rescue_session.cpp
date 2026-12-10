// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/rescue_session.h"

#include "app/ui_request.h"

namespace mister::ui {

namespace {

[[nodiscard]] constexpr bool ends_rescue(app::RescueAct act) noexcept {
    return act == app::RescueAct::Keep
        || act == app::RescueAct::RestoreBackup
        || act == app::RescueAct::GoBack;
}

}

bool RescueSession::ask(app::RescueAct act) noexcept {
    TASTY_SEAT_BODY(RescueSession);
    const proto::CorrelationTag tag = asks_ ? asks_->push(app::UiRequest::Rescue{.act = act})
                                            : proto::kUncaused;
    if (tag == proto::kUncaused) {
        refusals_.add();
        return false;
    }

    sent_ = tag;
    sent_act_ = act;
    if (act == app::RescueAct::SafePicture)
        active_ = true;
    return true;
}

void RescueSession::on(const app::Event::RescueAnswered& ans, proto::CorrelationTag tag) noexcept {
    TASTY_SEAT_BODY(RescueSession);
    if (!sent_ || tag != *sent_ || !sent_act_ || ans.act != *sent_act_)
        return;
    sent_.reset();
    sent_act_.reset();
    verdict_ = ans.verdict;
    const bool carried = ans.verdict != app::RescueVerdict::WriteFailed;
    switch (ans.act) {
        case app::RescueAct::SafePicture:
            if (ans.verdict == app::RescueVerdict::Applied
                || ans.verdict == app::RescueVerdict::Reloading) {
                analog_ = svc::SafeAnalogStep{};
            }
            reload_owed_ = ans.verdict == app::RescueVerdict::Reloading;
            break;
        case app::RescueAct::NextAnalogSet:
            if (ans.verdict == app::RescueVerdict::Applied)
                analog_ = analog_.next();
            break;
        case app::RescueAct::Keep:
            if (ans.verdict == app::RescueVerdict::Written)
                kept_ = true;
            break;
        case app::RescueAct::RestoreBackup:
        case app::RescueAct::GoBack:
        case app::RescueAct::kCount:
            break;
    }
    if (ends_rescue(ans.act) && carried)
        active_ = false;
}

bool RescueSession::take_reload() noexcept {
    TASTY_SEAT_BODY(RescueSession);
    const bool owed = reload_owed_;
    reload_owed_ = false;
    return owed;
}

}
