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

bool HdDeviceState::FactRow::shown(const HdDeviceState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(FactRow);
    return s.fact_shown_(fact_, cx.at);
}

Row HdDeviceState::FactRow::describe(const HdDeviceState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(FactRow);
    return s.fact_row_(fact_, cx.at);
}

Transition HdDeviceState::FactRow::select(HdDeviceState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(FactRow);
    return s.fact_select_(fact_, cx.at);
}

Transition HdDeviceState::FactRow::step(HdDeviceState& s, CycleDir dir, const RowCx& cx) {
    TASTY_SEAT_BODY(FactRow);
    s.fact_step_(fact_, dir, cx.at);
    return Transition{};
}

HdDeviceState::HdDeviceState(const HdPlanInputs& in)
    : device_(in.arg.device().value_or(svc::KeyHash{})) {
    TASTY_SEAT_BODY(HdDeviceState);
    if (const infra::OptRef<const RosterEntry> e = entry_(in.at.view())) {
        lock_target_ = e->player.value_or(svc::kPlayers.front());
        if (const infra::OptRef<SettingsPort> port = in.at.ctx.settings)
            deadzone_ = device_deadzone(*port, *e).value_or(svc::SettingNumber{});
    }
    settle_(in.at);
}

HdDevicePlan::HdDevicePlan(const HdPlanInputs& in) : HdRowPlan<HdDeviceState>(in) {
    TASTY_SEAT_BODY(HdDevicePlan);
    using Fact = HdDeviceState::Fact;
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
        list_.add(std::make_unique<HdDeviceState::FactRow>(f));
    }

    for (const SettingLayoutRow& r : kSettingLayout) {
        if (r.kind != SettingLayoutRow::Kind::Key)
            continue;
        if (r.key != svc::SettingId::WheelForce && r.key != svc::SettingId::WheelRange)
            continue;
        std::unique_ptr<IRow> row = settings_row_for(r);
        if (row)
            list_.add(std::move(row)).gate = HdDeviceState::Gate::Wheel;
    }
}

infra::OptRef<const RosterEntry> HdDeviceState::entry_(const PageView& at) const noexcept {
    const app::input::DeviceRoster* roster = controller_roster(at.ctx);
    if (!roster)
        return {};
    return roster->find(device_);
}

void HdDeviceState::settle_(PageCall& at) {
    TASTY_SEAT_BODY(HdDeviceState);
    const infra::OptRef<const RosterEntry> e = entry_(at.view());
    title_ = e ? device_name_shown(at.ctx, *e) : std::string(kTitle);
    wheel_ = e && e->kind == app::input::DeviceKind::Wheel;
}

bool HdDeviceState::fact_shown_(Fact f, const PageView& at) const {
    TASTY_SEAT_BODY(HdDeviceState);
    const infra::OptRef<const RosterEntry> e = entry_(at);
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

Row HdDeviceState::fact_row_(Fact f, const PageView& at) const {
    TASTY_SEAT_BODY(HdDeviceState);
    const infra::OptRef<const RosterEntry> e = entry_(at);
    const infra::OptRef<SettingsPort> port = at.ctx.settings;
    const bool verbs = e && at.ctx.controllers;
    const bool edits = e && port && access_.present(at);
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
            const std::optional<infra::Percent> level = e ? device_battery(at.ctx, *e)
                                                          : std::nullopt;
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
            const std::optional<Lock> held = edits ? lock_(at) : std::nullopt;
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
            r = toggle("Use as spinner", edits && spinner_on_(at));
            r.enabled = edits;
            return r;
        case Fact::Separate:
            r = toggle(
                "Separate controllers",
                edits && entry_at_(svc::SettingId::NoMergeVidpid, vid_pid_digits(*e), at)
            );
            r.enabled = edits;
            return r;
        case Fact::OwnMap:
            r = toggle(
                "Own button map",
                edits && entry_at_(svc::SettingId::ControllerUniqueMapping, vid_pid_digits(*e), at)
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
                edits && entry_at_(svc::SettingId::KeyboardAsJoystick, vid_pid_digits(*e), at)
            );
            r.enabled = edits;
            return r;
        case Fact::Forget: {
            const bool asked = forget_until_.has_value();
            r = fact(
                RowKind::Action,
                {.label = "Forget button maps", .value = asked ? "Select again" : ""}
            );
            r.enabled = verbs && at.ctx.writes;
            return r;
        }
        case Fact::Count:
            break;
    }
    return r;
}

Transition HdDeviceState::fact_select_(Fact f, PageCall& at) {
    TASTY_SEAT_BODY(HdDeviceState);
    const infra::OptRef<const RosterEntry> e = entry_(at.view());
    const infra::OptRef<SettingsPort> port = at.ctx.settings;
    if (!e) {
        refusals_.add();
        return Transition{};
    }
    switch (f) {
        case Fact::Test:
        case Fact::Define:
            if (!at.ctx.controllers)
                break;
            return Transition::push(
                f == Fact::Test ? PageId::HdInputTester : PageId::HdDefineWizard,
                PageArg{device_}
            );
        case Fact::Lock: {
            if (!port)
                break;
            if (const std::optional<Lock> held = lock_(at.view())) {
                (void)write_entry_(
                    player_lock_key(held->player),
                    svc::SettingEdit::remove_entry(held->at),
                    at
                );
                return Transition{};
            }
            const std::string pattern = lock_pattern(*e);
            const std::optional<svc::SettingValue> v = svc::SettingValue::text(pattern);
            if (pattern.empty() || !v)
                break;
            (void)write_entry_(player_lock_key(lock_target_), svc::SettingEdit::add_entry(*v), at);
            return Transition{};
        }
        case Fact::Spinner: {
            if (!port)
                break;
            if (spinner_on_(at.view())) {
                (void)access_.write(svc::SettingId::SpinnerVid, svc::SettingEdit::remove(), at);
                (void)access_.write(svc::SettingId::SpinnerPid, svc::SettingEdit::remove(), at);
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
            (void)access_.write(svc::SettingId::SpinnerVid, svc::SettingEdit::assign(*vid), at);
            (void)access_.write(svc::SettingId::SpinnerPid, svc::SettingEdit::assign(*pid), at);
            return Transition{};
        }
        case Fact::Separate: {
            if (!port)
                break;
            const std::string digits = vid_pid_digits(*e);
            if (const std::optional<EntryIndex>
                    index = entry_at_(svc::SettingId::NoMergeVidpid, digits, at.view())) {
                (void)write_entry_(
                    svc::SettingId::NoMergeVidpid,
                    svc::SettingEdit::remove_entry(*index),
                    at
                );
                return Transition{};
            }
            const std::optional<svc::SettingValue> v = svc::SettingValue::text(
                std::string{kHexPrefix} + digits
            );
            if (!v)
                break;
            (void)write_entry_(svc::SettingId::NoMergeVidpid, svc::SettingEdit::add_entry(*v), at);
            return Transition{};
        }
        case Fact::OwnMap: {
            if (!port)
                break;
            const std::string digits = vid_pid_digits(*e);
            if (const std::optional<EntryIndex>
                    index = entry_at_(svc::SettingId::ControllerUniqueMapping, digits, at.view())) {
                (void)write_entry_(
                    svc::SettingId::ControllerUniqueMapping,
                    svc::SettingEdit::remove_entry(*index),
                    at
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
                svc::SettingEdit::add_entry(*v),
                at
            );
            return Transition{};
        }
        case Fact::DeadZone: {
            if (!port || deadzone_pending_)
                break;
            if (const std::optional<DeadzoneRow> old = deadzone_row(*port, *e)) {

                if (write_entry_(
                        svc::SettingId::Deadzone,
                        svc::SettingEdit::remove_entry(old->at),
                        at
                    ))
                    deadzone_pending_ = deadzone_;
                return Transition{};
            }
            const std::optional<svc::SettingValue> v = deadzone_text(*e, deadzone_);
            if (!v)
                break;
            (void)write_entry_(svc::SettingId::Deadzone, svc::SettingEdit::add_entry(*v), at);
            return Transition{};
        }
        case Fact::UseJoystick: {
            if (!port)
                break;
            const std::string digits = vid_pid_digits(*e);
            if (const std::optional<EntryIndex>
                    index = entry_at_(svc::SettingId::KeyboardAsJoystick, digits, at.view())) {
                (void)write_entry_(
                    svc::SettingId::KeyboardAsJoystick,
                    svc::SettingEdit::remove_entry(*index),
                    at
                );
                return Transition{};
            }
            const std::optional<svc::SettingValue> v = svc::SettingValue::text(
                std::string{kHexPrefix} + digits
            );
            if (!v)
                break;
            (void)write_entry_(
                svc::SettingId::KeyboardAsJoystick,
                svc::SettingEdit::add_entry(*v),
                at
            );
            return Transition{};
        }
        case Fact::Forget: {
            if (!at.ctx.writes || !at.ctx.controllers)
                break;
            const std::optional<os::RawMonotonicClock::time_point> now = access_.now(at.view());
            if (!now)
                break;

            if (!forget_until_ || forget_until_->expired_at(*now)) {
                forget_until_ = os::Deadline::at_point(*now + kForgetWindow);
                return Transition{};
            }
            forget_until_.reset();
            if (!forget_joystick_maps(*e, engine_core_of(at.ctx).core, *at.ctx.writes))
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

void HdDeviceState::fact_step_(Fact f, CycleDir dir, PageCall& at) {
    TASTY_SEAT_BODY(HdDeviceState);
    switch (f) {
        case Fact::Lock:
            if (lock_(at.view())) {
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
            (void)fact_select_(f, at);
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

std::optional<EntryIndex> HdDeviceState::entry_at_(
    svc::SettingId id,
    std::string_view text,
    const PageView& at
) const {
    TASTY_SEAT_BODY(HdDeviceState);
    const infra::OptRef<SettingsPort> port = at.ctx.settings;
    if (!port)
        return std::nullopt;
    return find_entry(*port, id, [&](std::string_view entry) {
        return HexSpelling{entry} == HexSpelling{text};
    });
}

std::optional<HdDeviceState::Lock> HdDeviceState::lock_(const PageView& at) const {
    TASTY_SEAT_BODY(HdDeviceState);
    const infra::OptRef<const RosterEntry> e = entry_(at);
    const infra::OptRef<SettingsPort> port = at.ctx.settings;
    if (!e || !port)
        return std::nullopt;
    const std::string pattern = lock_pattern(*e);
    if (pattern.empty())
        return std::nullopt;
    for (const svc::PlayerIndex p : svc::kPlayers) {
        const std::optional<EntryIndex> index = find_entry(
            *port,
            player_lock_key(p),
            [&](std::string_view entry) { return infra::ieq(entry, pattern); }
        );
        if (index)
            return Lock{.player = p, .at = *index};
    }
    return std::nullopt;
}

bool HdDeviceState::spinner_on_(const PageView& at) const {
    TASTY_SEAT_BODY(HdDeviceState);
    const infra::OptRef<const RosterEntry> e = entry_(at);
    if (!e || !at.ctx.settings)
        return false;
    const std::optional<svc::SettingNumber> vid = access_.current(svc::SettingId::SpinnerVid, at)
                                                      .as_number();
    const std::optional<svc::SettingNumber> pid = access_.current(svc::SettingId::SpinnerPid, at)
                                                      .as_number();
    const std::optional<std::uint16_t> v = vid ? vid->id16() : std::nullopt;
    const std::optional<std::uint16_t> p = pid ? pid->id16() : std::nullopt;
    return v && p && svc::Vid{*v} == e->vid && svc::Pid{*p} == e->pid;
}

bool HdDeviceState::list_busy_(const PageView& at) const {
    TASTY_SEAT_BODY(HdDeviceState);
    const std::optional<os::RawMonotonicClock::time_point> now = access_.now(at);
    return list_until_ && now && !list_until_->expired_at(*now);
}

bool HdDeviceState::write_entry_(svc::SettingId id, const svc::SettingEdit& edit, PageCall& at) {
    TASTY_SEAT_BODY(HdDeviceState);
    if (list_busy_(at.view())) {
        refusals_.add();
        return false;
    }
    if (!access_.write(id, edit, at))
        return false;
    if (const std::optional<os::RawMonotonicClock::time_point> now = access_.now(at.view()))
        list_until_ = os::Deadline::at_point(*now + kListWait);
    return true;
}

PageId HdDevicePlan::id() const {
    TASTY_SEAT_BODY(HdDevicePlan);
    return PageId::HdControllerDevice;
}

std::string_view HdDevicePlan::title() const {
    TASTY_SEAT_BODY(HdDevicePlan);
    return state_.title_;
}

Footnote HdDevicePlan::row_footnote(RowIndex i, const PageView& at) const {
    TASTY_SEAT_BODY(HdDevicePlan);

    struct FactWords {
        HdDeviceState::Fact fact;
        std::string_view help;
        svc::SettingId key = svc::SettingId::kCount;
    };

    constexpr std::array<FactWords, infra::ordinal(HdDeviceState::Fact::Count)> kWords{{
        {.fact = HdDeviceState::Fact::Kind, .help = "What kind of device this is."},
        {.fact = HdDeviceState::Fact::Connection, .help = "How the device reaches MiSTer."},
        {.fact = HdDeviceState::Fact::Ids, .help = "The vendor and product ids."},
        {.fact = HdDeviceState::Fact::Map,
         .help = "Where the button map comes from: the default, its own file or a database."},
        {.fact = HdDeviceState::Fact::Player, .help = "The player slot the device holds now."},
        {.fact = HdDeviceState::Fact::Battery,
         .help = "The level the device reports over Bluetooth."},
        {.fact = HdDeviceState::Fact::Test, .help = "Shows this device's buttons and sticks live."},
        {.fact = HdDeviceState::Fact::Define,
         .help = "Define this device's buttons with the device alone."},
        {.fact = HdDeviceState::Fact::Lock,
         .help = "Left/Right picks the player; Select locks or unlocks.",
         .key = svc::SettingId::Player1Controller},
        {.fact = HdDeviceState::Fact::Spinner,
         .help = "This mouse drives the core's spinner.",
         .key = svc::SettingId::SpinnerVid},
        {.fact = HdDeviceState::Fact::Separate,
         .help = "Each node of this device becomes its own controller.",
         .key = svc::SettingId::NoMergeVidpid},
        {.fact = HdDeviceState::Fact::OwnMap,
         .help = "This device keeps a button map apart from same-model devices.",
         .key = svc::SettingId::ControllerUniqueMapping},
        {.fact = HdDeviceState::Fact::DeadZone,
         .help = "Left/Right sets the stick dead zone; Select saves it.",
         .key = svc::SettingId::Deadzone},
        {.fact = HdDeviceState::Fact::UseJoystick,
         .help = "This keyboard's keys play as a joystick.",
         .key = svc::SettingId::KeyboardAsJoystick},
        {.fact = HdDeviceState::Fact::Forget,
         .help = "Select twice removes this device's own button map files."},
    }};
    static_assert(
        infra::rows_are_ordinal<infra::ordinal(HdDeviceState::Fact::Count)>(
            kWords,
            &FactWords::fact
        ),
        "kWords: one row per Fact, each naming its own Fact"
    );
    Footnote note = state_.access_.footnote(row_key(i), at);

    if (const auto words = RowSpan<const FactWords>{kWords}.find(i)) {
        if (!state_.entry_(at)) {
            (void)note.help.assign(kGoneHelp);
        } else {
            (void)note.help.assign(words->help);
        }

        const svc::SettingId key = words->key == svc::SettingId::Player1Controller
            ? player_lock_key(state_.lock_target_)
            : words->key;
        if (key != svc::SettingId::kCount)
            (void)note.key_line.assign(svc::traits_of(key).ini_key);
    }
    return note;
}

infra::Tally HdDevicePlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdDevicePlan);
    return state_.refusals_.sum(state_.access_.refusals());
}

void HdDevicePlan::refresh(PageCall& at) {
    TASTY_SEAT_BODY(HdDevicePlan);
    state_.settle_(at);
    if (!state_.deadzone_pending_ || state_.list_busy_(at.view()))
        return;
    const infra::OptRef<const RosterEntry> e = state_.entry_(at.view());
    const infra::OptRef<SettingsPort> port = at.ctx.settings;
    const svc::SettingNumber radius = *state_.deadzone_pending_;
    state_.deadzone_pending_.reset();

    if (!e || !port || deadzone_row(*port, *e)) {
        state_.refusals_.add();
        return;
    }
    const std::optional<svc::SettingValue> v = deadzone_text(*e, radius);
    if (!v) {
        state_.refusals_.add();
        return;
    }
    (void)state_.write_entry_(svc::SettingId::Deadzone, svc::SettingEdit::add_entry(*v), at);
}

ConnectDemand HdDevicePlan::connect_demand() const {
    TASTY_SEAT_BODY(HdDevicePlan);
    return ConnectDemand::bluetooth(svc::connect::BtPageMode::Paired, PairStart::Pick);
}

ISettingHost::Shown HdDeviceState::shown(svc::SettingId id, const PageView& at) const {
    TASTY_SEAT_BODY(HdDeviceState);
    return access_.shown(id, at);
}

void HdDeviceState::step(svc::SettingId id, CycleDir dir, PageCall& at) {
    TASTY_SEAT_BODY(HdDeviceState);
    access_.step(id, dir, at);
}

Transition HdDeviceState::open(svc::SettingId id, PageCall& at) {
    TASTY_SEAT_BODY(HdDeviceState);
    return access_.open(id, at);
}

void HdDeviceState::refuse() {
    TASTY_SEAT_BODY(HdDeviceState);
    refusals_.add();
}

void HdDeviceState::set(svc::SettingId id, const svc::SettingEdit& edit, PageCall& at) {
    TASTY_SEAT_BODY(HdDeviceState);
    (void)access_.write(id, edit, at);
}

std::optional<Transition> HdDevicePlan::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(HdDevicePlan);
    return state_.access_.answer(answer, at);
}

}
