// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_device_plan.h"

#include <array>
#include <charconv>
#include <chrono>
#include <cstddef>
#include <system_error>
#include <utility>

#include "infra/ascii.h"
#include "infra/decimal_text.h"
#include "infra/message_sum.h"
#include "infra/ordinal_rows.h"
#include "infra/parse_int.h"
#include "svc/config/setting_read.h"
#include "svc/config/setting_traits.h"
#include "svc/config/setting_value.h"
#include "app/recents/ui_write_lane.h"
#include "ui/engine_map_docs.h"
#include "ui/hd_advanced_plans.h"
#include "ui/device_faces.h"
#include "ui/hd_rows/hd_gated_row.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_arg.h"
#include "ui/page_context.h"
#include "ui/row_cx.h"
#include "ui/settings/setting_layout.h"
#include "ui/settings/settings_plan.h"
#include "ui/settings/settings_port.h"
#include "ui/slot_id.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;
using app::hd::IconId;
using app::input::RosterEntry;
using EntryIndex = svc::SettingEdit::EntryIndex;

constexpr std::string_view kHexPrefix = "0x";
constexpr std::string_view kEntrySeparator = ", ";
constexpr std::string_view kUidEnd = ", \t";
constexpr std::string_view kIdSeparator = ":";
constexpr std::string_view kPercentSign = "%";
constexpr std::string_view kOn = "On";
constexpr std::string_view kOff = "Off";
constexpr std::string_view kNone = "-";
constexpr std::string_view kTitle = "Device";
constexpr std::string_view kGoneHelp = "This controller is not connected.";

constexpr std::chrono::seconds kForgetWindow{3};

std::string_view origin_word(svc::MapOrigin origin) noexcept {
    switch (origin) {
        case svc::MapOrigin::Default:
            return "default";
        case svc::MapOrigin::File:
            return "own file";
        case svc::MapOrigin::UserDatabase:
            return "user database";
        case svc::MapOrigin::Database:
            return "database";
    }
    return "default";
}

constexpr std::chrono::milliseconds kListWait = 3 * SettingsPort::kQuiet;
constexpr svc::SettingStep kDeadzoneStep{1};

std::string vid_pid_digits(const RosterEntry& e) {
    std::string out{e.vid.padded_text().c_str()};
    out += e.pid.padded_text().c_str();
    return out;
}

struct HexSpelling {
    std::string_view v;

    [[nodiscard]] std::string_view body() const noexcept {
        std::string_view s = v;
        if (infra::istarts_with(s, kHexPrefix))
            s.remove_prefix(kHexPrefix.size());
        while (s.size() > 1 && s.front() == '0')
            s.remove_prefix(1);
        return s;
    }

    friend bool operator==(HexSpelling a, HexSpelling b) noexcept {
        return infra::ieq(a.body(), b.body());
    }
};

std::optional<std::string> decimal_of_hex(std::string_view digits) {
    const std::optional<std::uint32_t> packed = infra::parse_int<std::uint32_t>(
        digits,
        infra::Radix::Hex
    );
    if (!packed)
        return std::nullopt;
    return std::string{infra::DecimalText{*packed}.view()};
}

std::string lock_pattern(const RosterEntry& e) {
    if (e.addr)
        return std::string(e.addr->format().view());
    return std::string(e.id.view());
}

std::optional<std::string> entry_text(const SettingsPort& port, svc::SettingId id, EntryIndex at) {
    const std::optional<svc::SettingValue> v = svc::setting_entry_in(port.config(), id, at);
    if (!v)
        return std::nullopt;
    return std::string(v->as_text().value_or(std::string_view{}));
}

template <class Match>
std::optional<EntryIndex> find_entry(const SettingsPort& port, svc::SettingId id, Match match) {
    for (std::size_t row = 0;; ++row) {
        const std::optional<EntryIndex> at = EntryIndex::of_row(row);
        if (!at)
            break;
        const std::optional<std::string> text = entry_text(port, id, *at);
        if (!text)
            break;
        if (match(std::string_view{*text}))
            return at;
    }
    return std::nullopt;
}

struct DeadzoneRow {
    EntryIndex at{};
    svc::SettingNumber radius{};
};

std::optional<svc::SettingNumber> radius_of(std::string_view line, HexSpelling uid) {
    const std::size_t end = line.find_first_of(kUidEnd);
    if (end == std::string_view::npos || HexSpelling{line.substr(0, end)} != uid)
        return std::nullopt;
    std::string_view rest = line.substr(end);
    while (!rest.empty() && kUidEnd.find(rest.front()) != std::string_view::npos)
        rest.remove_prefix(1);
    std::int64_t n = 0;
    const auto [stop, ec] = std::from_chars(rest.data(), rest.data() + rest.size(), n);
    if (ec != std::errc{} || stop != rest.data() + rest.size())
        return std::nullopt;
    return svc::SettingNumber::of_wide(n);
}

std::optional<DeadzoneRow> deadzone_row(const SettingsPort& port, const RosterEntry& e) {
    const std::string digits = vid_pid_digits(e);
    std::optional<svc::SettingNumber> radius{};
    const std::optional<EntryIndex> at = find_entry(
        port,
        svc::SettingId::Deadzone,
        [&](std::string_view line) {
            radius = radius_of(line, HexSpelling{digits});
            return radius.has_value();
        }
    );
    if (!at || !radius)
        return std::nullopt;
    return DeadzoneRow{*at, *radius};
}

std::optional<svc::SettingValue> deadzone_text(const RosterEntry& e, svc::SettingNumber radius) {
    std::string text{kHexPrefix};
    text += vid_pid_digits(e);
    text += kEntrySeparator;
    text += radius.decimal_text().view();
    return svc::SettingValue::text(text);
}

bool deadzone_valid(svc::SettingNumber n) noexcept {
    const std::optional<std::uint8_t> b = n.byte();
    return b && svc::Deadzone::of(*b).has_value();
}

svc::PlayerIndex next_player(svc::PlayerIndex p, CycleDir dir) noexcept {
    const std::size_t n = svc::kPlayers.size();
    std::size_t i = 0;
    while (i < n && svc::kPlayers[i] != p)
        ++i;
    if (i == n)
        return svc::kPlayers.front();
    return svc::kPlayers[dir == CycleDir::Next ? (i + 1) % n : (i + n - 1) % n];
}

struct RowWords {
    std::string_view label;
    std::string_view value{};
};

Row fact(RowKind kind, RowWords words) {
    Row r{};
    r.kind = kind;
    (void)r.label.assign(words.label);
    (void)r.value.assign(words.value);
    return r;
}

Row toggle(std::string_view label, bool on) {
    Row r = fact(RowKind::Toggle, {.label = label, .value = on ? kOn : kOff});
    if (on)
        r.fill = infra::Percent::kFull;
    r.steps = true;
    return r;
}

}

std::optional<svc::SettingNumber> device_deadzone(const SettingsPort& port, const RosterEntry& e) {
    const std::optional<DeadzoneRow> row = deadzone_row(port, e);
    if (!row)
        return std::nullopt;
    return row->radius;
}

bool HdDevicePlan::FactRow::shown() const {
    TASTY_SEAT_BODY(FactRow);
    return plan_.fact_shown_(fact_);
}

Row HdDevicePlan::FactRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(FactRow);
    return plan_.fact_row_(fact_);
}

Transition HdDevicePlan::FactRow::select(const RowCx&) {
    TASTY_SEAT_BODY(FactRow);
    return plan_.fact_select_(fact_);
}

Transition HdDevicePlan::FactRow::step(CycleDir dir, const RowCx&) {
    TASTY_SEAT_BODY(FactRow);
    plan_.fact_step_(fact_, dir);
    return Transition{};
}

HdDevicePlan::HdDevicePlan(const HdPlanInputs& in)
    : ctx_(in.ctx),
      device_(in.arg.device().value_or(svc::KeyHash{})),
      access_(in.ctx.settings, in.ctx.clock, in.ctx.launches.confirm) {
    TASTY_SEAT_BODY(HdDevicePlan);
    static constexpr std::array kFacts{
        Fact::Kind,
        Fact::Connection,
        Fact::Ids,
        Fact::Map,
        Fact::Player,
        Fact::Battery,
        Fact::Test,
        Fact::Define,
        Fact::Lock,
        Fact::Spinner,
        Fact::Separate,
        Fact::OwnMap,
        Fact::DeadZone,
        Fact::UseJoystick,
        Fact::Forget
    };
    static_assert(
        [] {
            for (std::size_t i = 0; i < kFacts.size(); ++i)
                if (infra::ordinal(kFacts[i]) != i)
                    return false;
            return kFacts.size() == infra::ordinal(Fact::Count);
        }(),
        "every fact once, in row order"
    );
    for (const Fact f : kFacts) {
        owned_.push_back(std::make_unique<FactRow>(*this, f));
        refs_.emplace_back(*owned_.back());
    }

    for (const SettingLayoutRow& r : kSettingLayout) {
        if (r.kind != SettingLayoutRow::Kind::Key)
            continue;
        if (r.key != svc::SettingId::WheelForce && r.key != svc::SettingId::WheelRange)
            continue;
        std::unique_ptr<IRow> row = settings_row_for(r);
        if (!row)
            continue;
        inner_.push_back(std::move(row));
        owned_.push_back(std::make_unique<HdGatedRow>(*inner_.back(), wheel_));
        refs_.emplace_back(*owned_.back());
    }
    if (const infra::OptRef<const RosterEntry> e = entry_()) {
        lock_target_ = e->player.value_or(svc::kPlayers.front());
        if (const infra::OptRef<SettingsPort> port = access_.port())
            deadzone_ = device_deadzone(*port, *e).value_or(svc::SettingNumber{});
    }
    settle_();
}

infra::OptRef<const RosterEntry> HdDevicePlan::entry_() const noexcept {
    const app::input::DeviceRoster* roster = controller_roster(ctx_);
    if (!roster)
        return {};
    return roster->find(device_);
}

void HdDevicePlan::settle_() {
    TASTY_SEAT_BODY(HdDevicePlan);
    const infra::OptRef<const RosterEntry> e = entry_();
    title_ = e ? device_name_shown(ctx_, *e) : std::string(kTitle);
    wheel_ = e && e->kind == app::input::DeviceKind::Wheel;
}

bool HdDevicePlan::fact_shown_(Fact f) const {
    TASTY_SEAT_BODY(HdDevicePlan);
    const infra::OptRef<const RosterEntry> e = entry_();
    switch (f) {
        case Fact::Battery:
            return e && e->addr.has_value();
        case Fact::Spinner:
            return e
                && (e->kind == app::input::DeviceKind::Mouse
                    || e->kind == app::input::DeviceKind::Spinner);
        case Fact::UseJoystick:
            return e && e->kind == app::input::DeviceKind::Keyboard;
        case Fact::Forget:
            return e.has_value();
        case Fact::Test:

            return !e || e->kind != app::input::DeviceKind::Keyboard;
        case Fact::Kind:
        case Fact::Connection:
        case Fact::Ids:
        case Fact::Map:
        case Fact::Player:
        case Fact::Define:
        case Fact::Lock:
        case Fact::Separate:
        case Fact::OwnMap:
        case Fact::DeadZone:
        case Fact::Count:
            break;
    }
    return true;
}

Row HdDevicePlan::fact_row_(Fact f) const {
    TASTY_SEAT_BODY(HdDevicePlan);
    const infra::OptRef<const RosterEntry> e = entry_();
    const infra::OptRef<SettingsPort> port = access_.port();
    const bool verbs = e && ctx_.controllers;
    const bool edits = e && port && access_.present();
    Row r{};
    switch (f) {
        case Fact::Kind:
            r = fact(
                RowKind::ReadOut,
                {.label = "Kind", .value = e ? device_kind_word(e->kind) : kNone}
            );
            if (e)
                r.icon = device_kind_icon(e->kind);
            return r;
        case Fact::Connection:
            r = fact(
                RowKind::ReadOut,
                {.label = "Connection", .value = e ? device_bus_word(e->bus) : kNone}
            );
            if (e)
                r.value_icon = device_bus_icon(e->bus);
            return r;
        case Fact::Ids: {
            std::string ids{kNone};
            if (e) {
                ids = e->vid.padded_text().c_str();
                ids += kIdSeparator;
                ids += e->pid.padded_text().c_str();
            }
            return fact(RowKind::ReadOut, {.label = "IDs", .value = ids});
        }
        case Fact::Map:
            if (!e)
                return fact(RowKind::ReadOut, {.label = "Map from", .value = kNone});
            return fact(RowKind::ReadOut, {.label = "Map from", .value = origin_word(e->map)});
        case Fact::Player:
            r = fact(
                RowKind::ReadOut,
                {.label = "Player",
                 .value = e && e->player ? player_word(*e->player) : std::string_view{"None"}}
            );
            r.icon = IconId::PlayerChip;
            return r;
        case Fact::Battery: {
            const std::optional<infra::Percent> level = e ? device_battery(ctx_, *e) : std::nullopt;
            std::string shown{"Unknown"};
            if (level) {
                shown = level->text().view();
                shown += kPercentSign;
            }
            r = fact(RowKind::ReadOut, {.label = "Battery", .value = shown});
            r.value_icon = battery_icon(level);
            return r;
        }
        case Fact::Test:
            r = fact(RowKind::Action, {.label = "Test"});
            r.enabled = verbs;
            return r;
        case Fact::Define:
            r = fact(RowKind::Action, {.label = "Define buttons"});
            r.enabled = verbs;
            return r;
        case Fact::Lock: {
            const std::optional<Lock> held = edits ? lock_() : std::nullopt;
            if (held) {
                r = fact(
                    RowKind::Value,
                    {.label = "Locked to player", .value = player_word(held->player)}
                );
            } else {
                r = fact(
                    RowKind::Value,
                    {.label = "Lock to player", .value = player_word(lock_target_)}
                );
                r.steps = edits;
            }
            r.icon = IconId::PlayerChip;
            r.enabled = edits;
            return r;
        }
        case Fact::Spinner:
            r = toggle("Use as spinner", edits && spinner_on_());
            r.enabled = edits;
            return r;
        case Fact::Separate:
            r = toggle(
                "Separate controllers",
                edits && entry_at_(svc::SettingId::NoMergeVidpid, vid_pid_digits(*e))
            );
            r.enabled = edits;
            return r;
        case Fact::OwnMap:
            r = toggle(
                "Own button map",
                edits && entry_at_(svc::SettingId::ControllerUniqueMapping, vid_pid_digits(*e))
            );
            r.enabled = edits;
            return r;
        case Fact::DeadZone: {
            const svc::SettingNumber shown = deadzone_pending_.value_or(deadzone_);
            r = fact(RowKind::Value, {.label = "Dead zone", .value = shown.decimal_text().view()});
            r.steps = edits;
            r.enabled = edits;
            return r;
        }
        case Fact::UseJoystick:
            r = toggle(
                "Use as joystick",
                edits && entry_at_(svc::SettingId::KeyboardAsJoystick, vid_pid_digits(*e))
            );
            r.enabled = edits;
            return r;
        case Fact::Forget: {
            const bool asked = forget_until_.has_value();
            r = fact(
                RowKind::Action,
                {.label = "Forget button maps", .value = asked ? "Select again" : ""}
            );
            r.enabled = verbs && ctx_.writes;
            return r;
        }
        case Fact::Count:
            break;
    }
    return r;
}

Transition HdDevicePlan::fact_select_(Fact f) {
    TASTY_SEAT_BODY(HdDevicePlan);
    const infra::OptRef<const RosterEntry> e = entry_();
    const infra::OptRef<SettingsPort> port = access_.port();
    if (!e) {
        refusals_.add();
        return Transition{};
    }
    switch (f) {
        case Fact::Test:
        case Fact::Define:
            if (!ctx_.controllers)
                break;
            return Transition::push(
                f == Fact::Test ? PageId::HdInputTester : PageId::HdDefineWizard,
                PageArg{device_}
            );
        case Fact::Lock: {
            if (!port)
                break;
            if (const std::optional<Lock> held = lock_()) {
                (void)write_entry_(
                    player_lock_key(held->player),
                    svc::SettingEdit::remove_entry(held->at)
                );
                return Transition{};
            }
            const std::string pattern = lock_pattern(*e);
            const std::optional<svc::SettingValue> v = svc::SettingValue::text(pattern);
            if (pattern.empty() || !v)
                break;
            (void)write_entry_(player_lock_key(lock_target_), svc::SettingEdit::add_entry(*v));
            return Transition{};
        }
        case Fact::Spinner: {
            if (!port)
                break;
            if (spinner_on_()) {
                (void)access_.write(svc::SettingId::SpinnerVid, svc::SettingEdit::remove());
                (void)access_.write(svc::SettingId::SpinnerPid, svc::SettingEdit::remove());
                return Transition{};
            }
            const std::optional<svc::SettingValue> vid = svc::SettingValue::text(
                std::string{kHexPrefix} + e->vid.padded_text().c_str()
            );
            const std::optional<svc::SettingValue> pid = svc::SettingValue::text(
                std::string{kHexPrefix} + e->pid.padded_text().c_str()
            );
            if (!vid || !pid)
                break;
            (void)access_.write(svc::SettingId::SpinnerVid, svc::SettingEdit::assign(*vid));
            (void)access_.write(svc::SettingId::SpinnerPid, svc::SettingEdit::assign(*pid));
            return Transition{};
        }
        case Fact::Separate: {
            if (!port)
                break;
            const std::string digits = vid_pid_digits(*e);
            if (const std::optional<EntryIndex> at = entry_at_(
                    svc::SettingId::NoMergeVidpid,
                    digits
                )) {
                (void)write_entry_(
                    svc::SettingId::NoMergeVidpid,
                    svc::SettingEdit::remove_entry(*at)
                );
                return Transition{};
            }
            const std::optional<svc::SettingValue> v = svc::SettingValue::text(
                std::string{kHexPrefix} + digits
            );
            if (!v)
                break;
            (void)write_entry_(svc::SettingId::NoMergeVidpid, svc::SettingEdit::add_entry(*v));
            return Transition{};
        }
        case Fact::OwnMap: {
            if (!port)
                break;
            const std::string digits = vid_pid_digits(*e);
            if (const std::optional<EntryIndex> at = entry_at_(
                    svc::SettingId::ControllerUniqueMapping,
                    digits
                )) {
                (void)write_entry_(
                    svc::SettingId::ControllerUniqueMapping,
                    svc::SettingEdit::remove_entry(*at)
                );
                return Transition{};
            }
            const std::optional<std::string> decimal = decimal_of_hex(digits);
            const std::optional<svc::SettingValue> v = decimal ? svc::SettingValue::text(*decimal)
                                                               : std::nullopt;
            if (!v)
                break;
            (void)write_entry_(
                svc::SettingId::ControllerUniqueMapping,
                svc::SettingEdit::add_entry(*v)
            );
            return Transition{};
        }
        case Fact::DeadZone: {
            if (!port || deadzone_pending_)
                break;
            if (const std::optional<DeadzoneRow> old = deadzone_row(*port, *e)) {

                if (write_entry_(svc::SettingId::Deadzone, svc::SettingEdit::remove_entry(old->at)))
                    deadzone_pending_ = deadzone_;
                return Transition{};
            }
            const std::optional<svc::SettingValue> v = deadzone_text(*e, deadzone_);
            if (!v)
                break;
            (void)write_entry_(svc::SettingId::Deadzone, svc::SettingEdit::add_entry(*v));
            return Transition{};
        }
        case Fact::UseJoystick: {
            if (!port)
                break;
            const std::string digits = vid_pid_digits(*e);
            if (const std::optional<EntryIndex> at = entry_at_(
                    svc::SettingId::KeyboardAsJoystick,
                    digits
                )) {
                (void)write_entry_(
                    svc::SettingId::KeyboardAsJoystick,
                    svc::SettingEdit::remove_entry(*at)
                );
                return Transition{};
            }
            const std::optional<svc::SettingValue> v = svc::SettingValue::text(
                std::string{kHexPrefix} + digits
            );
            if (!v)
                break;
            (void)write_entry_(svc::SettingId::KeyboardAsJoystick, svc::SettingEdit::add_entry(*v));
            return Transition{};
        }
        case Fact::Forget: {
            if (!ctx_.writes || !ctx_.controllers)
                break;
            const std::optional<os::RawMonotonicClock::time_point> now = access_.now();
            if (!now)
                break;

            if (!forget_until_ || forget_until_->expired_at(*now)) {
                forget_until_ = os::Deadline::at_point(*now + kForgetWindow);
                return Transition{};
            }
            forget_until_.reset();
            if (!forget_joystick_maps(*e, engine_core_of(ctx_).core, *ctx_.writes))
                break;
            return Transition{};
        }
        case Fact::Kind:
        case Fact::Connection:
        case Fact::Ids:
        case Fact::Map:
        case Fact::Player:
        case Fact::Battery:
            return Transition{};
        case Fact::Count:
            break;
    }
    refusals_.add();
    return Transition{};
}

void HdDevicePlan::fact_step_(Fact f, CycleDir dir) {
    TASTY_SEAT_BODY(HdDevicePlan);
    switch (f) {
        case Fact::Lock:
            if (lock_()) {
                refusals_.add();
                return;
            }
            lock_target_ = next_player(lock_target_, dir);
            return;
        case Fact::DeadZone: {
            const svc::SettingNumber next = dir == CycleDir::Next ? deadzone_ + kDeadzoneStep
                                                                  : deadzone_ - kDeadzoneStep;
            if (deadzone_valid(next))
                deadzone_ = next;
            return;
        }
        case Fact::Spinner:
        case Fact::Separate:
        case Fact::OwnMap:
        case Fact::UseJoystick:
            (void)fact_select_(f);
            return;
        case Fact::Kind:
        case Fact::Connection:
        case Fact::Ids:
        case Fact::Map:
        case Fact::Player:
        case Fact::Battery:
        case Fact::Test:
        case Fact::Define:
        case Fact::Forget:
        case Fact::Count:
            break;
    }
}

std::optional<EntryIndex> HdDevicePlan::entry_at_(svc::SettingId id, std::string_view text) const {
    TASTY_SEAT_BODY(HdDevicePlan);
    const infra::OptRef<SettingsPort> port = access_.port();
    if (!port)
        return std::nullopt;
    return find_entry(*port, id, [&](std::string_view entry) {
        return HexSpelling{entry} == HexSpelling{text};
    });
}

std::optional<HdDevicePlan::Lock> HdDevicePlan::lock_() const {
    TASTY_SEAT_BODY(HdDevicePlan);
    const infra::OptRef<const RosterEntry> e = entry_();
    const infra::OptRef<SettingsPort> port = access_.port();
    if (!e || !port)
        return std::nullopt;
    const std::string pattern = lock_pattern(*e);
    if (pattern.empty())
        return std::nullopt;
    for (const svc::PlayerIndex p : svc::kPlayers) {
        const std::optional<EntryIndex> at = find_entry(
            *port,
            player_lock_key(p),
            [&](std::string_view entry) { return infra::ieq(entry, pattern); }
        );
        if (at)
            return Lock{.player = p, .at = *at};
    }
    return std::nullopt;
}

bool HdDevicePlan::spinner_on_() const {
    TASTY_SEAT_BODY(HdDevicePlan);
    const infra::OptRef<const RosterEntry> e = entry_();
    if (!e || !access_.port())
        return false;
    const std::optional<svc::SettingNumber> vid = access_.current(svc::SettingId::SpinnerVid)
                                                      .as_number();
    const std::optional<svc::SettingNumber> pid = access_.current(svc::SettingId::SpinnerPid)
                                                      .as_number();
    const std::optional<std::uint16_t> v = vid ? vid->id16() : std::nullopt;
    const std::optional<std::uint16_t> p = pid ? pid->id16() : std::nullopt;
    return v && p && svc::Vid{*v} == e->vid && svc::Pid{*p} == e->pid;
}

bool HdDevicePlan::list_busy_() const {
    TASTY_SEAT_BODY(HdDevicePlan);
    const std::optional<os::RawMonotonicClock::time_point> now = access_.now();
    return list_until_ && now && !list_until_->expired_at(*now);
}

bool HdDevicePlan::write_entry_(svc::SettingId id, const svc::SettingEdit& edit) {
    TASTY_SEAT_BODY(HdDevicePlan);
    if (list_busy_()) {
        refusals_.add();
        return false;
    }
    if (!access_.write(id, edit))
        return false;
    if (const std::optional<os::RawMonotonicClock::time_point> now = access_.now())
        list_until_ = os::Deadline::at_point(*now + kListWait);
    return true;
}

PageId HdDevicePlan::id() const {
    TASTY_SEAT_BODY(HdDevicePlan);
    return PageId::HdControllerDevice;
}

std::string_view HdDevicePlan::title() const {
    TASTY_SEAT_BODY(HdDevicePlan);
    return title_;
}

std::span<const std::reference_wrapper<IRow>> HdDevicePlan::rows() const {
    TASTY_SEAT_BODY(HdDevicePlan);
    return refs_;
}

RowCx HdDevicePlan::row_cx() const {
    TASTY_SEAT_BODY(HdDevicePlan);
    return RowCx{.settings = infra::OptRef<ISettingHost>{host_}};
}

Footnote HdDevicePlan::footnote(const IRow& focused) const {
    TASTY_SEAT_BODY(HdDevicePlan);

    struct FactWords {
        Fact fact;
        std::string_view help;
        svc::SettingId key = svc::SettingId::kCount;
    };

    constexpr std::array<FactWords, infra::ordinal(Fact::Count)> kWords{{
        {.fact = Fact::Kind, .help = "What kind of device this is."},
        {.fact = Fact::Connection, .help = "How the device reaches MiSTer."},
        {.fact = Fact::Ids, .help = "The vendor and product ids."},
        {.fact = Fact::Map,
         .help = "Where the button map comes from: the default, its own file or a database."},
        {.fact = Fact::Player, .help = "The player slot the device holds now."},
        {.fact = Fact::Battery, .help = "The level the device reports over Bluetooth."},
        {.fact = Fact::Test, .help = "Shows this device's buttons and sticks live."},
        {.fact = Fact::Define, .help = "Define this device's buttons with the device alone."},
        {.fact = Fact::Lock,
         .help = "Left/Right picks the player; Select locks or unlocks.",
         .key = svc::SettingId::Player1Controller},
        {.fact = Fact::Spinner,
         .help = "This mouse drives the core's spinner.",
         .key = svc::SettingId::SpinnerVid},
        {.fact = Fact::Separate,
         .help = "Each node of this device becomes its own controller.",
         .key = svc::SettingId::NoMergeVidpid},
        {.fact = Fact::OwnMap,
         .help = "This device keeps a button map apart from same-model devices.",
         .key = svc::SettingId::ControllerUniqueMapping},
        {.fact = Fact::DeadZone,
         .help = "Left/Right sets the stick dead zone; Select saves it.",
         .key = svc::SettingId::Deadzone},
        {.fact = Fact::UseJoystick,
         .help = "This keyboard's keys play as a joystick.",
         .key = svc::SettingId::KeyboardAsJoystick},
        {.fact = Fact::Forget, .help = "Select twice removes this device's own button map files."},
    }};
    static_assert(
        infra::rows_are_ordinal<infra::ordinal(Fact::Count)>(kWords, &FactWords::fact),
        "kWords: one row per Fact, each naming its own Fact"
    );
    Footnote note = access_.footnote(focused);
    for (std::size_t i = 0; i < owned_.size() && i < kWords.size(); ++i) {
        if (owned_[i].get() != &focused)
            continue;
        if (!entry_()) {
            (void)note.help.assign(kGoneHelp);
        } else {
            (void)note.help.assign(kWords[i].help);
        }

        const svc::SettingId key = kWords[i].key == svc::SettingId::Player1Controller
            ? player_lock_key(lock_target_)
            : kWords[i].key;
        if (key != svc::SettingId::kCount)
            (void)note.key_line.assign(svc::traits_of(key).ini_key);
    }
    return note;
}

infra::Tally HdDevicePlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdDevicePlan);
    return refusals_.sum(access_.refusals());
}

void HdDevicePlan::refresh(const SystemFacts&, const SessionFacts&) {
    TASTY_SEAT_BODY(HdDevicePlan);
    settle_();
    if (!deadzone_pending_ || list_busy_())
        return;
    const infra::OptRef<const RosterEntry> e = entry_();
    const infra::OptRef<SettingsPort> port = access_.port();
    const svc::SettingNumber radius = *deadzone_pending_;
    deadzone_pending_.reset();

    if (!e || !port || deadzone_row(*port, *e)) {
        refusals_.add();
        return;
    }
    const std::optional<svc::SettingValue> v = deadzone_text(*e, radius);
    if (!v) {
        refusals_.add();
        return;
    }
    (void)write_entry_(svc::SettingId::Deadzone, svc::SettingEdit::add_entry(*v));
}

ConnectDemand HdDevicePlan::connect_demand() const {
    TASTY_SEAT_BODY(HdDevicePlan);
    return ConnectDemand::bluetooth(svc::connect::BtPageMode::Paired, PairStart::Pick);
}

ISettingHost::Shown HdDevicePlan::shown(svc::SettingId id) const {
    TASTY_SEAT_BODY(HdDevicePlan);
    return access_.shown(id);
}

void HdDevicePlan::step(svc::SettingId id, CycleDir dir) {
    TASTY_SEAT_BODY(HdDevicePlan);
    access_.step(id, dir);
}

Transition HdDevicePlan::open(svc::SettingId id) {
    TASTY_SEAT_BODY(HdDevicePlan);
    return access_.open(id);
}

void HdDevicePlan::refuse() {
    TASTY_SEAT_BODY(HdDevicePlan);
    refusals_.add();
}

void HdDevicePlan::set(svc::SettingId id, const svc::SettingEdit& edit) {
    TASTY_SEAT_BODY(HdDevicePlan);
    (void)access_.write(id, edit);
}

}
