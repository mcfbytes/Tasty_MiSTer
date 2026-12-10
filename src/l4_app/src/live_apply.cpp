// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/live_apply.h"

#include <span>
#include <vector>

#include "app/core_ini.h"
#include "app/owner_push.h"
#include "app/settings_writer.h"
#include "infra/message_sum.h"
#include "svc/config/ini_rescue_edit.h"
#include "svc/config/setting_traits.h"

namespace mister::app {
namespace {

[[nodiscard]] bool trial_key(svc::SettingId id) noexcept {
    return infra::ordinal(id) < svc::kSettingCount && svc::runs_trial(id);
}

[[nodiscard]] bool wrote(svc::SettingVerdict v) noexcept {
    return v == svc::SettingVerdict::Written
        || v == svc::SettingVerdict::WrittenShadowed
        || v == svc::SettingVerdict::Unchanged;
}

}

LiveApply::LiveApply(const Wiring& w) noexcept
    : core_ini_(w.core_ini),
      writer_(w.writer),
      core_mode_(w.core_mode),
      link_(w.link),
      owner_events_(w.owner_events.producer()),
      tally_(w.tally),
      clock_(w.clock),
      display_id_(w.display_id) {}

void LiveApply::bound(proto::ConfSwitches sent) noexcept {
    TASTY_SEAT_BODY(LiveApply);
    key_map_.bound(sent);
    key_map_owed_ = false;
}

void LiveApply::unbound() noexcept {
    TASTY_SEAT_BODY(LiveApply);
    key_map_.unbound();
    key_map_owed_ = false;
}

void LiveApply::on(const UiRequest::TrialSetting& req, const UiRequest::Head& head) {
    TASTY_SEAT_BODY(LiveApply);
    const svc::IniEdit& edit = req.edit;
    if (!trial_key(edit.id))
        return answer_(edit.id, TrialAnswer::Refused, head.tag);
    if (core_ini_.overlay().kind() == VideoOverlay::Rescue)
        return answer_(edit.id, TrialAnswer::Busy, head.tag);
    switch (core_ini_.trial_effect(edit)) {
        case CoreIni::TrialEffect::WouldNotLay:
            return answer_(edit.id, TrialAnswer::Refused, head.tag);
        case CoreIni::TrialEffect::NoChange:
            return answer_(edit.id, TrialAnswer::NoEffect, head.tag);
        case CoreIni::TrialEffect::Changes:
            break;
    }
    const os::Deadline backstop = os::Deadline::in(clock_, TrialOverlay::kBackstop);
    if (!core_ini_.overlay().begin_trial(edit, backstop))
        return answer_(edit.id, TrialAnswer::Refused, head.tag);
    trial_id_ = edit.id;
    trial_tag_ = head.tag;
    apply_overlay_();
    answer_(edit.id, TrialAnswer::Applied, head.tag);
}

void LiveApply::on(const UiRequest::TrialEnd& req, const UiRequest::Head& head) {
    TASTY_SEAT_BODY(LiveApply);
    if (core_ini_.overlay().kind() != VideoOverlay::Trial)
        return answer_(trial_id_, TrialAnswer::Refused, head.tag);
    switch (req.end) {
        case TrialEndAct::Keep: {

            const std::span<const svc::IniEdit> asked = core_ini_.overlay().kept();
            const std::vector<svc::IniEdit> edits(asked.begin(), asked.end());

            bool landed = true;
            for (const svc::IniEdit& edit : edits) {
                const svc::SettingVerdict v = writer_.on(UiRequest::SetIniKey{.edit = edit}, head);
                landed = wrote(v) && landed;
            }
            return end_trial_(landed ? TrialAnswer::Kept : TrialAnswer::KeepFailed, head.tag);
        }
        case TrialEndAct::Revert:
            return end_trial_(TrialAnswer::Reverted, head.tag);
    }
    answer_(trial_id_, TrialAnswer::Refused, head.tag);
}

void LiveApply::on(const UiRequest::Rescue& req, const UiRequest::Head& head) {
    TASTY_SEAT_BODY(LiveApply);
    TrialOverlay& overlay = core_ini_.overlay();
    const bool rescuing = overlay.kind() == VideoOverlay::Rescue;
    switch (req.act) {
        case RescueAct::SafePicture:
            return on_safe_picture_(head.tag);
        case RescueAct::NextAnalogSet:
            if (!rescuing)
                return answer_(req.act, RescueVerdict::Refused, head.tag);
            overlay.begin_rescue(overlay.analog().next(), overlay.direct_video_off());
            apply_overlay_();
            return answer_(req.act, RescueVerdict::Applied, head.tag);
        case RescueAct::Keep:
            if (!rescuing)
                return answer_(req.act, RescueVerdict::Refused, head.tag);
            return on_rescue_write_(req.act, head.tag);
        case RescueAct::RestoreBackup:
            return on_rescue_write_(req.act, head.tag);
        case RescueAct::GoBack:
            overlay.drop();
            apply_overlay_();
            return answer_(req.act, RescueVerdict::Applied, head.tag);
        case RescueAct::kCount:
            break;
    }
    answer_(req.act, RescueVerdict::Refused, head.tag);
}

void LiveApply::on_safe_picture_(CorrelationTag tag) {
    TASTY_SEAT_BODY(LiveApply);

    trial_id_ = svc::SettingId::kCount;
    const bool reload = direct_video_in_force_();
    core_ini_.overlay().begin_rescue(svc::SafeAnalogStep{}, reload);
    apply_overlay_();

    if (reload)
        reload_owed_ = true;
    const RescueVerdict verdict = reload ? RescueVerdict::Reloading : RescueVerdict::Applied;
    answer_(RescueAct::SafePicture, verdict, tag);
}

void LiveApply::on_rescue_write_(RescueAct act, CorrelationTag tag) {
    TASTY_SEAT_BODY(LiveApply);
    if (act == RescueAct::Keep) {
        const svc::IniRescueEdit edit{
            .analog = core_ini_.overlay().analog(),
            .direct_video_off = core_ini_.overlay().direct_video_off()
        };
        if (!wrote(writer_.rescue(edit)))
            return answer_(act, RescueVerdict::WriteFailed, tag);
        core_ini_.overlay().drop();
        apply_overlay_();
        return answer_(act, RescueVerdict::Written, tag);
    }
    const svc::SettingVerdict v = writer_.restore_backup();
    send_key_map_();
    if (wrote(v))
        return answer_(act, RescueVerdict::Written, tag);
    answer_(act, writer_.backed_up() ? RescueVerdict::WriteFailed : RescueVerdict::NoBackup, tag);
}

bool LiveApply::direct_video_in_force_() const noexcept {
    TASTY_SEAT_BODY(LiveApply);
    using B = proto::ConfSwitches::Bit;
    const std::optional<proto::ConfSwitches> latched = key_map_.bound_word();
    return core_ini_.in_force_switches().has(B::DirectVideo)
        || (latched && latched->has(B::DirectVideo));
}

void LiveApply::after_write() {
    TASTY_SEAT_BODY(LiveApply);
    send_key_map_();
}

void LiveApply::tick() {
    TASTY_SEAT_BODY(LiveApply);
    const TrialOverlay& overlay = core_ini_.overlay();
    if (overlay.kind() == VideoOverlay::Trial) {
        if (const auto due = overlay.backstop(); due && due->expired(clock_))
            end_trial_(TrialAnswer::BackstopReverted, trial_tag_);
    }
    if (const auto mode = core_mode_reader_.take_if_changed(core_mode_)) {
        if (core_ini_.take_core_mode(*mode))
            send_key_map_();
    }
    if (display_id_) {
        if (const auto id = display_id_reader_.take_if_changed(*display_id_)) {
            if (core_ini_.take_display_id(*id))
                send_key_map_();
        }
    }
    if (key_map_owed_)
        send_key_map_();
}

std::optional<os::Deadline> LiveApply::next_due() const noexcept {
    TASTY_SEAT_BODY(LiveApply);
    std::optional<os::Deadline> due{};
    if (core_ini_.overlay().kind() == VideoOverlay::Trial)
        due = core_ini_.overlay().backstop();
    if (key_map_owed_) {
        const os::Deadline retry = os::Deadline::in(clock_, kKeyMapRetry);
        if (!due || retry.at() < due->at())
            due = retry;
    }
    return due;
}

bool LiveApply::take_reload_owed() noexcept {
    TASTY_SEAT_BODY(LiveApply);
    const bool owed = reload_owed_;
    reload_owed_ = false;
    return owed;
}

void LiveApply::apply_overlay_() {
    TASTY_SEAT_BODY(LiveApply);
    core_ini_.republish_in_force();
    send_key_map_();
}

void LiveApply::end_trial_(TrialAnswer answer, CorrelationTag tag) {
    TASTY_SEAT_BODY(LiveApply);
    const svc::SettingId id = trial_id_;
    trial_id_ = svc::SettingId::kCount;
    core_ini_.overlay().drop();
    apply_overlay_();
    answer_(id, answer, tag);
}

void LiveApply::send_key_map_() {
    TASTY_SEAT_BODY(LiveApply);
    const std::optional<proto::LinkOp::SetKeyMap> op = key_map_.next(core_ini_.in_force_switches());
    key_map_owed_ = false;
    if (!op)
        return;

    if (push_refusing(link_, tally_, *op)) {
        key_map_.took(*op);
    } else {
        key_map_owed_ = true;
    }
}

void LiveApply::answer_(svc::SettingId id, TrialAnswer answer, CorrelationTag tag) noexcept {
    TASTY_SEAT_BODY(LiveApply);
    owner_events_.push(
        Event::TrialAnswered{.id = id, .answer = answer},
        Event::Head{ERR_SITE(), {}, tag}
    );
}

void LiveApply::answer_(RescueAct act, RescueVerdict verdict, CorrelationTag tag) noexcept {
    TASTY_SEAT_BODY(LiveApply);
    owner_events_.push(
        Event::RescueAnswered{.act = act, .verdict = verdict},
        Event::Head{ERR_SITE(), {}, tag}
    );
}

}
