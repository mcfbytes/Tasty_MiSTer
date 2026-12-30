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
    : core_mode_(w.core_mode),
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

void LiveApply::on(
    const UiRequest::TrialSetting& req,
    const UiRequest::Head& head,
    const With& with
) {
    TASTY_SEAT_BODY(LiveApply);
    const svc::IniEdit& edit = req.edit;
    if (!trial_key(edit.id))
        return answer_(edit.id, TrialAnswer::Refused, head.tag, with.io);
    if (with.ini.overlay().kind() == VideoOverlay::Rescue)
        return answer_(edit.id, TrialAnswer::Busy, head.tag, with.io);
    switch (with.ini.trial_effect(edit)) {
        case CoreIni::TrialEffect::WouldNotLay:
            return answer_(edit.id, TrialAnswer::Refused, head.tag, with.io);
        case CoreIni::TrialEffect::NoChange:
            return answer_(edit.id, TrialAnswer::NoEffect, head.tag, with.io);
        case CoreIni::TrialEffect::Changes:

            if (with.front_end && svc::sets_refresh_match(edit.id))
                return answer_(edit.id, TrialAnswer::NeedsGame, head.tag, with.io);
            break;
    }
    const os::Deadline backstop = os::Deadline::in(
        clock_,
        TrialOverlay::kBackstop + svc::lock_wait_of(edit.id, with.genlock)
    );
    if (!with.ini.overlay().begin_trial(edit, backstop))
        return answer_(edit.id, TrialAnswer::Refused, head.tag, with.io);
    trial_id_ = edit.id;
    trial_tag_ = head.tag;
    apply_overlay_(with);
    answer_(edit.id, TrialAnswer::Applied, head.tag, with.io);
}

void LiveApply::on(const UiRequest::TrialEnd& req, const UiRequest::Head& head, const With& with) {
    TASTY_SEAT_BODY(LiveApply);
    if (with.ini.overlay().kind() != VideoOverlay::Trial)
        return answer_(trial_id_, TrialAnswer::Refused, head.tag, with.io);
    switch (req.end) {
        case TrialEndAct::Keep: {

            const std::span<const svc::IniEdit> asked = with.ini.overlay().kept();
            const std::vector<svc::IniEdit> edits(asked.begin(), asked.end());

            bool landed = true;
            for (const svc::IniEdit& edit : edits) {
                const svc::SettingVerdict
                    v = with.writer.on(UiRequest::SetIniKey{.edit = edit}, head, with.ini, with.io);
                landed = wrote(v) && landed;
            }
            return end_trial_(landed ? TrialAnswer::Kept : TrialAnswer::KeepFailed, head.tag, with);
        }
        case TrialEndAct::Revert:
            return end_trial_(TrialAnswer::Reverted, head.tag, with);
    }
    answer_(trial_id_, TrialAnswer::Refused, head.tag, with.io);
}

void LiveApply::on(const UiRequest::Rescue& req, const UiRequest::Head& head, const With& with) {
    TASTY_SEAT_BODY(LiveApply);
    TrialOverlay& overlay = with.ini.overlay();
    const bool rescuing = overlay.kind() == VideoOverlay::Rescue;
    switch (req.act) {
        case RescueAct::SafePicture:
            return on_safe_picture_(head.tag, with);
        case RescueAct::NextAnalogSet:
            if (!rescuing)
                return answer_(req.act, RescueVerdict::Refused, head.tag, with.io);
            overlay.begin_rescue(overlay.analog().next(), overlay.direct_video_off());
            apply_overlay_(with);
            return answer_(req.act, RescueVerdict::Applied, head.tag, with.io);
        case RescueAct::Keep:
            if (!rescuing)
                return answer_(req.act, RescueVerdict::Refused, head.tag, with.io);
            return on_rescue_write_(req.act, head.tag, with);
        case RescueAct::RestoreBackup:
            return on_rescue_write_(req.act, head.tag, with);
        case RescueAct::GoBack:
            overlay.drop();
            apply_overlay_(with);
            return answer_(req.act, RescueVerdict::Applied, head.tag, with.io);
        case RescueAct::kCount:
            break;
    }
    answer_(req.act, RescueVerdict::Refused, head.tag, with.io);
}

void LiveApply::on_safe_picture_(CorrelationTag tag, const With& with) {
    TASTY_SEAT_BODY(LiveApply);

    trial_id_ = svc::SettingId::kCount;
    const bool reload = direct_video_in_force_(with.ini);
    with.ini.overlay().begin_rescue(svc::SafeAnalogStep{}, reload);
    apply_overlay_(with);

    if (reload)
        reload_owed_ = true;
    const RescueVerdict verdict = reload ? RescueVerdict::Reloading : RescueVerdict::Applied;
    answer_(RescueAct::SafePicture, verdict, tag, with.io);
}

void LiveApply::on_rescue_write_(RescueAct act, CorrelationTag tag, const With& with) {
    TASTY_SEAT_BODY(LiveApply);
    if (act == RescueAct::Keep) {
        const svc::IniRescueEdit edit{
            .analog = with.ini.overlay().analog(),
            .direct_video_off = with.ini.overlay().direct_video_off()
        };
        if (!wrote(with.writer.rescue(edit, with.ini)))
            return answer_(act, RescueVerdict::WriteFailed, tag, with.io);
        with.ini.overlay().drop();
        apply_overlay_(with);
        return answer_(act, RescueVerdict::Written, tag, with.io);
    }
    const svc::SettingVerdict v = with.writer.restore_backup(with.ini);
    send_key_map_(with);
    if (wrote(v))
        return answer_(act, RescueVerdict::Written, tag, with.io);
    answer_(
        act,
        with.writer.backed_up() ? RescueVerdict::WriteFailed : RescueVerdict::NoBackup,
        tag,
        with.io
    );
}

bool LiveApply::direct_video_in_force_(const CoreIni& ini) const noexcept {
    TASTY_SEAT_BODY(LiveApply);
    using B = proto::ConfSwitches::Bit;
    const std::optional<proto::ConfSwitches> latched = key_map_.bound_word();
    return ini.in_force_switches().has(B::DirectVideo) || (latched && latched->has(B::DirectVideo));
}

void LiveApply::after_write(const With& with) {
    TASTY_SEAT_BODY(LiveApply);
    send_key_map_(with);
}

void LiveApply::tick(const With& with) {
    TASTY_SEAT_BODY(LiveApply);
    const TrialOverlay& overlay = with.ini.overlay();
    if (overlay.kind() == VideoOverlay::Trial) {
        if (const auto due = overlay.backstop(); due && due->expired(clock_))
            end_trial_(TrialAnswer::BackstopReverted, trial_tag_, with);
    }
    if (const auto mode = core_mode_reader_.take_if_changed(core_mode_)) {
        if (with.ini.take_core_mode(*mode))
            send_key_map_(with);
    }
    if (display_id_) {
        if (const auto id = display_id_reader_.take_if_changed(*display_id_)) {
            if (with.ini.take_display_id(*id))
                send_key_map_(with);
        }
    }
    if (key_map_owed_)
        send_key_map_(with);
}

std::optional<os::Deadline> LiveApply::next_due(const CoreIni& ini) const noexcept {
    TASTY_SEAT_BODY(LiveApply);
    std::optional<os::Deadline> due{};
    if (ini.overlay().kind() == VideoOverlay::Trial)
        due = ini.overlay().backstop();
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

void LiveApply::owe_reload() noexcept {
    TASTY_SEAT_BODY(LiveApply);
    reload_owed_ = true;
}

void LiveApply::apply_overlay_(const With& with) {
    TASTY_SEAT_BODY(LiveApply);
    with.ini.republish_in_force();
    send_key_map_(with);
}

void LiveApply::end_trial_(TrialAnswer answer, CorrelationTag tag, const With& with) {
    TASTY_SEAT_BODY(LiveApply);
    const svc::SettingId id = trial_id_;
    trial_id_ = svc::SettingId::kCount;
    with.ini.overlay().drop();
    apply_overlay_(with);
    answer_(id, answer, tag, with.io);
}

void LiveApply::send_key_map_(const With& with) {
    TASTY_SEAT_BODY(LiveApply);
    const std::optional<proto::LinkOp::SetKeyMap> op = key_map_.next(with.ini.in_force_switches());
    key_map_owed_ = false;
    if (!op)
        return;

    if (push_refusing(with.io, *op)) {
        key_map_.took(*op);
    } else {
        key_map_owed_ = true;
    }
}

void LiveApply::answer_(
    svc::SettingId id,
    TrialAnswer answer,
    CorrelationTag tag,
    OwnerIo& io
) noexcept {
    TASTY_SEAT_BODY(LiveApply);
    io.events.push(
        Event::TrialAnswered{.id = id, .answer = answer},
        Event::Head{ERR_SITE(), {}, tag}
    );
}

void LiveApply::answer_(
    RescueAct act,
    RescueVerdict verdict,
    CorrelationTag tag,
    OwnerIo& io
) noexcept {
    TASTY_SEAT_BODY(LiveApply);
    io.events.push(
        Event::RescueAnswered{.act = act, .verdict = verdict},
        Event::Head{ERR_SITE(), {}, tag}
    );
}

}
