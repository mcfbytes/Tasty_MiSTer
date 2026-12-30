// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/trial_session.h"

#include "app/ui_request.h"
#include "svc/config/setting_traits.h"

namespace mister::ui {

bool TrialSession::live() const noexcept {
    TASTY_SEAT_BODY(TrialSession);
    return phase_ == Phase::Asked || phase_ == Phase::OnTrial || phase_ == Phase::Ending;
}

bool TrialSession::holds(svc::SettingId id) const noexcept {
    TASTY_SEAT_BODY(TrialSession);
    return live() && edit_.id == id;
}

bool TrialSession::begin(const svc::IniEdit& edit, Time now) noexcept {
    TASTY_SEAT_BODY(TrialSession);
    if (live() || !asks_) {
        refusals_.add();
        return false;
    }
    edit_ = edit;
    countdown_ = kCountdown + svc::lock_wait_of(edit.id, genlock_);
    answer_.reset();

    const proto::CorrelationTag tag = asks_->push(app::UiRequest::TrialSetting{.edit = edit});
    if (tag == proto::kUncaused) {
        refusals_.add();
        settle_(Phase::Refused);
        return false;
    }
    asked_ = tag;
    ended_ = proto::kUncaused;
    phase_ = Phase::Asked;
    ends_at_ = now + kCountdown;
    return true;
}

bool TrialSession::keep() noexcept {
    TASTY_SEAT_BODY(TrialSession);
    if (phase_ != Phase::OnTrial) {
        refusals_.add();
        return false;
    }
    return end_(app::TrialEndAct::Keep);
}

bool TrialSession::revert() noexcept {
    TASTY_SEAT_BODY(TrialSession);
    if (phase_ != Phase::Asked && phase_ != Phase::OnTrial) {
        refusals_.add();
        return false;
    }
    return end_(app::TrialEndAct::Revert);
}

void TrialSession::abandon() noexcept {
    TASTY_SEAT_BODY(TrialSession);
    if (phase_ == Phase::Asked || phase_ == Phase::OnTrial)
        (void)revert();
}

bool TrialSession::pump(Time now) noexcept {
    TASTY_SEAT_BODY(TrialSession);
    switch (phase_) {
        case Phase::Asked:
            if (ends_at_ && now >= *ends_at_)
                (void)revert();
            break;
        case Phase::OnTrial:

            if (!ends_at_) {
                ends_at_ = now + countdown_;
            } else if (now >= *ends_at_) {
                (void)revert();
            }
            break;
        case Phase::Ending:
            if (!ends_at_) {
                ends_at_ = now + kCountdown;
            } else if (now >= *ends_at_) {
                settle_(Phase::Idle);
            }
            break;
        case Phase::Idle:
        case Phase::NoEffect:
        case Phase::Refused:
        case Phase::kCount:
            break;
    }
    const std::optional<std::chrono::seconds> shown = left(now);
    const bool moved = phase_ != drawn_phase_ || shown != drawn_left_;
    drawn_phase_ = phase_;
    drawn_left_ = shown;
    return moved;
}

bool TrialSession::due(Time now) const noexcept {
    TASTY_SEAT_BODY(TrialSession);
    if (phase_ != drawn_phase_)
        return true;
    if (!live())
        return false;
    if (!ends_at_ || now >= *ends_at_)
        return true;
    return left(now) != drawn_left_;
}

void TrialSession::on(const app::Event::TrialAnswered& ans, proto::CorrelationTag tag) noexcept {
    TASTY_SEAT_BODY(TrialSession);
    if (tag == proto::kUncaused || !live())
        return;
    const bool to_ask = tag == asked_;
    const bool to_end = phase_ == Phase::Ending && tag == ended_;
    if (!to_ask && !to_end)
        return;
    answer_ = ans.answer;
    switch (ans.answer) {
        case app::TrialAnswer::Applied:
            if (phase_ == Phase::Asked) {
                phase_ = Phase::OnTrial;
                ends_at_.reset();
            }
            break;
        case app::TrialAnswer::NoEffect:
        case app::TrialAnswer::NeedsGame:
            if (phase_ == Phase::Asked)
                settle_(Phase::NoEffect);
            break;
        case app::TrialAnswer::Busy:
        case app::TrialAnswer::Refused:
            refusals_.add();
            if (to_end) {
                settle_(Phase::Idle);
            } else if (phase_ == Phase::Asked) {
                settle_(Phase::Refused);
            }
            break;
        case app::TrialAnswer::Reverted:
        case app::TrialAnswer::BackstopReverted:
        case app::TrialAnswer::Kept:
            settle_(Phase::Idle);
            break;
        case app::TrialAnswer::KeepFailed:

            refusals_.add();
            settle_(Phase::Refused);
            break;
        case app::TrialAnswer::kCount:
            break;
    }
}

std::optional<std::chrono::seconds> TrialSession::left(Time now) const noexcept {
    TASTY_SEAT_BODY(TrialSession);
    if (phase_ != Phase::OnTrial)
        return std::nullopt;
    if (!ends_at_)
        return countdown_;
    if (now >= *ends_at_)
        return std::chrono::seconds{};
    return std::chrono::ceil<std::chrono::seconds>(*ends_at_ - now);
}

bool TrialSession::end_(app::TrialEndAct act) noexcept {
    if (!asks_) {
        refusals_.add();
        return false;
    }
    const proto::CorrelationTag tag = asks_->push(app::UiRequest::TrialEnd{.end = act});
    if (tag == proto::kUncaused) {
        refusals_.add();
        return false;
    }
    ended_ = tag;
    phase_ = Phase::Ending;
    ends_at_.reset();
    return true;
}

void TrialSession::settle_(Phase to) noexcept {
    phase_ = to;
    ends_at_.reset();
}

}
