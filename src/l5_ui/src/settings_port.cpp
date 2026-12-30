// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/settings_port.h"

#include <optional>
#include <span>
#include <utility>

#include "infra/message_sum.h"
#include "svc/config/setting_read.h"
#include "svc/config/setting_source.h"

namespace mister::ui {

namespace {

[[nodiscard]] constexpr bool whole_key(svc::SettingEdit::Kind k) noexcept {
    return k == svc::SettingEdit::Kind::Assign || k == svc::SettingEdit::Kind::Remove;
}

[[nodiscard]] constexpr bool known(svc::SettingId id) noexcept {
    return infra::ordinal(id) < svc::kSettingCount;
}

[[nodiscard]] constexpr bool landed(svc::SettingVerdict v) noexcept {
    return v == svc::SettingVerdict::Written || v == svc::SettingVerdict::WrittenShadowed;
}

}

SettingsPort::SettingsPort(const Wiring& w)
    : config_cell_(w.config),
      view_cell_(w.view),
      asks_(w.asks),
      rate_cell_(w.rate),
      trial_(w.asks),
      rescue_(w.asks),
      config_(std::make_unique<svc::ConfigSnapshot>()),
      config_scratch_(std::make_unique<svc::ConfigSnapshot>()),
      view_(std::make_unique<app::SettingsView>()),
      view_scratch_(std::make_unique<app::SettingsView>()),
      recent_(std::make_unique<RecentEdits>()) {}

SettingsPort::Moved SettingsPort::pump(Time now) noexcept {
    TASTY_SEAT_BODY(SettingsPort);
    Moved moved{};
    if (config_reader_.take_if_changed(config_cell_, *config_scratch_)) {
        *config_ = *config_scratch_;
        moved = {.any = true, .config = true};
    }
    if (view_reader_.take_if_changed(view_cell_, *view_scratch_)) {
        *view_ = *view_scratch_;
        moved.any = true;
    }
    if (rate_cell_ && rate_reader_.take_if_changed(*rate_cell_, rate_)) {
        trial_.genlock_offered(rate_.offered);
        moved.any = true;
    }

    for (auto s = oldest_unsent_(); s && s->last_touch + kQuiet <= now; s = oldest_unsent_()) {
        if (!send_(*s))
            break;
    }

    if (rescue_.active() && trial_.phase() == TrialSession::Phase::OnTrial)
        trial_.abandon();
    if (trial_.pump(now))
        moved.any = true;
    return moved;
}

bool SettingsPort::flush() noexcept {
    TASTY_SEAT_BODY(SettingsPort);
    for (auto s = oldest_unsent_(); s; s = oldest_unsent_()) {
        if (!send_(*s))
            return false;
    }
    return true;
}

bool SettingsPort::edits_sent_first() noexcept {
    TASTY_SEAT_BODY(SettingsPort);
    if (flush())
        return true;
    unsent_notice_ = true;
    return false;
}

bool SettingsPort::take_unsent_notice() noexcept {
    TASTY_SEAT_BODY(SettingsPort);
    return std::exchange(unsent_notice_, false);
}

bool SettingsPort::pending(Time now) const noexcept {
    TASTY_SEAT_BODY(SettingsPort);
    if (config_reader_.unread(config_cell_) || view_reader_.unread(view_cell_))
        return true;
    if (rate_cell_ && rate_reader_.unread(*rate_cell_))
        return true;
    if (trial_.due(now))
        return true;
    for (const Slot& s : slots_) {
        if (s.used && s.sent == proto::kUncaused && s.last_touch + kQuiet <= now)
            return true;
    }
    return false;
}

bool SettingsPort::queued() const noexcept {
    TASTY_SEAT_BODY(SettingsPort);
    for (const Slot& s : slots_) {
        if (s.used && s.sent == proto::kUncaused)
            return true;
    }
    return false;
}

bool SettingsPort::set(const svc::IniEdit& edit, Time now) noexcept {
    TASTY_SEAT_BODY(SettingsPort);
    const std::optional<svc::IniEdit> undo = undo_of_(edit);
    if (!queue_(edit, now))
        return false;
    if (undo)
        recent_->note({.made = edit, .undo = *undo});
    return true;
}

bool SettingsPort::undo_recent(RowIndex at, Time now) noexcept {
    TASTY_SEAT_BODY(SettingsPort);
    const infra::OptRef<const RecentEdits::Entry> held = recent_->find(at);
    if (!held || !queue_(held->undo, now))
        return false;
    (void)recent_->take_undo(at);
    return true;
}

std::optional<svc::IniEdit> SettingsPort::undo_of_(const svc::IniEdit& made) const noexcept {
    if (!whole_key(made.edit.kind()) || !known(made.id))
        return std::nullopt;
    using Source = svc::SettingSource::Kind;
    const Source source = view_->of(made.id).source.kind;
    const bool core = made.scope.kind() == svc::IniScope::Kind::Core;
    if (!core && !made.scope.is_global())
        return std::nullopt;

    if (!core && source != Source::Global && source != Source::Default)
        return std::nullopt;
    const std::optional<svc::SettingValue> queued = pending_value(made.id);
    const Source own = core ? Source::ExactCore : Source::Global;
    if (!queued && source != own) {
        if (made.edit.kind() == svc::SettingEdit::Kind::Remove)
            return std::nullopt;
        return svc::IniEdit{.id = made.id, .scope = made.scope, .edit = svc::SettingEdit::remove()};
    }
    const svc::SettingValue before = queued ? *queued : svc::setting_value_in(*config_, made.id);
    if (made.edit.value() == std::optional<svc::SettingValue>{before})
        return std::nullopt;
    return svc::IniEdit{
        .id = made.id,
        .scope = made.scope,
        .edit = svc::SettingEdit::assign(before)
    };
}

bool SettingsPort::queue_(const svc::IniEdit& edit, Time now) noexcept {
    if (!asks_ || !known(edit.id)) {
        refusals_.add();
        return false;
    }
    if (whole_key(edit.edit.kind())) {
        for (Slot& s : slots_) {
            if (!s.used || s.sent != proto::kUncaused || !whole_key(s.edit.edit.kind()))
                continue;
            if (s.edit.id != edit.id || s.edit.scope != edit.scope)
                continue;
            s.edit = edit;
            s.last_touch = now;
            return true;
        }
    }
    for (Slot& s : slots_) {
        if (s.used)
            continue;
        s = Slot{.edit = edit, .last_touch = now, .sent = proto::kUncaused, .used = true};
        return true;
    }
    refusals_.add();
    return false;
}

void SettingsPort::on(const app::Event::SettingWritten& done, proto::CorrelationTag tag) noexcept {
    TASTY_SEAT_BODY(SettingsPort);

    if (tag != proto::kUncaused) {
        for (Slot& s : slots_) {
            if (!s.used || s.sent == proto::kUncaused)
                continue;
            if (s.sent == tag || s.sent.minted_before(tag))
                s = Slot{};
        }
    }
    if (!known(done.id))
        return;
    KeyState& key = keys_[infra::ordinal(done.id)];
    key.verdict = done.verdict;

    const svc::ApplyClass apply = svc::traits_of(done.id).apply;
    svc::ApplyClass& waits = key.awaiting;
    if (landed(done.verdict) && apply != svc::ApplyClass::Live && waits != svc::ApplyClass::Reboot)
        waits = apply;
}

void SettingsPort::core_loaded() noexcept {
    TASTY_SEAT_BODY(SettingsPort);
    trial_.abandon();
    for (KeyState& key : keys_)
        if (key.awaiting == svc::ApplyClass::NextCore)
            key.awaiting = svc::ApplyClass::Live;
}

svc::ApplyClass SettingsPort::awaiting(svc::SettingId id) const noexcept {
    TASTY_SEAT_BODY(SettingsPort);
    if (!known(id))
        return svc::ApplyClass::Live;
    return keys_[infra::ordinal(id)].awaiting;
}

svc::ApplyClass SettingsPort::awaiting_any() const noexcept {
    TASTY_SEAT_BODY(SettingsPort);
    svc::ApplyClass widest = svc::ApplyClass::Live;
    for (const KeyState& key : keys_) {
        if (key.awaiting == svc::ApplyClass::Reboot)
            return key.awaiting;
        if (key.awaiting == svc::ApplyClass::NextCore)
            widest = key.awaiting;
    }
    return widest;
}

svc::SettingValue SettingsPort::in_force(svc::SettingId id) const {
    TASTY_SEAT_BODY(SettingsPort);
    const std::optional<svc::SettingValue> pending = pending_value(id);
    return pending ? *pending : svc::setting_value_in(config(), id);
}

std::optional<svc::SettingValue> SettingsPort::pending_value(svc::SettingId id) const noexcept {
    TASTY_SEAT_BODY(SettingsPort);

    if (trial_.holds(id))
        return std::nullopt;
    infra::OptRef<const Slot> newest{};
    for (const Slot& s : slots_) {
        if (!s.used || s.edit.id != id)
            continue;
        if (!newest || newest->last_touch < s.last_touch)
            newest = infra::OptRef<const Slot>{s};
    }
    if (!newest || newest->edit.edit.kind() != svc::SettingEdit::Kind::Assign)
        return std::nullopt;
    return newest->edit.edit.value();
}

svc::SettingVerdict SettingsPort::last_verdict(svc::SettingId id) const noexcept {
    TASTY_SEAT_BODY(SettingsPort);
    if (!known(id))
        return svc::SettingVerdict::Written;
    return keys_[infra::ordinal(id)].verdict;
}

infra::OptRef<SettingsPort::Slot> SettingsPort::oldest_unsent_() noexcept {
    infra::OptRef<Slot> oldest{};
    for (Slot& s : slots_) {
        if (!s.used || s.sent != proto::kUncaused)
            continue;
        if (!oldest || s.last_touch < oldest->last_touch)
            oldest = infra::OptRef<Slot>{s};
    }
    return oldest;
}

bool SettingsPort::send_(Slot& slot) noexcept {
    if (!asks_)
        return false;
    const proto::CorrelationTag tag = asks_->push(app::UiRequest::SetIniKey{.edit = slot.edit});
    if (tag == proto::kUncaused)
        return false;
    slot.sent = tag;
    return true;
}

void SettingsPort::on(const app::Event::TrialAnswered& ans, proto::CorrelationTag tag) noexcept {
    TASTY_SEAT_BODY(SettingsPort);
    trial_.on(ans, tag);
}

void SettingsPort::on(const app::Event::RescueAnswered& ans, proto::CorrelationTag tag) noexcept {
    TASTY_SEAT_BODY(SettingsPort);
    rescue_.on(ans, tag);
}

}
