// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input/autofire.h"

#include <chrono>
#include <ratio>
#include <string_view>
#include <utility>

#include "infra/decimal_text.h"
#include "proto/joy_bits.h"
#include "svc/input/device_report.h"
#include "svc/input/input_device.h"
#include "svc/input/quirk_id.h"

namespace mister::app::input {

namespace {

using svc::JoyMask;
using svc::input::AutofireFrame;
using svc::input::AutofireRateIndex;

using FramePeriod = std::chrono::duration<std::uint64_t, std::ratio<1, 60>>;

constexpr infra::ParkTimeout kFrameBound{17};

constexpr JoyMask kDirections = proto::kJoyMove;

struct BitName {
    JoyMask bit;
    std::string_view name;
};

constexpr std::array<BitName, 4> kDirectionNames{{
    {proto::kJoyRight, "Right"},
    {proto::kJoyLeft, "Left"},
    {proto::kJoyDown, "Down"},
    {proto::kJoyUp, "Up"},
}};
constexpr std::string_view kDirectionEnd = " ";
constexpr std::string_view kButtonWord = "Button ";
constexpr std::string_view kButtonEnd = "\n";
constexpr std::string_view kRateOff = "Autofire disabled";
constexpr std::string_view kRateOn = "Autofire: ";

}

Autofire::Autofire(const os::IClock& clock, infra::OptRef<const CoreFrameCell> frames) noexcept
    : clock_(clock),
      frames_(frames),
      clock_mark_(frame_on_clock_(clock.now())) {}

void Autofire::set_rules(svc::input::AutofireRules rules) noexcept {
    rules_ = rules;
}

bool Autofire::on_report(
    const svc::input::InputDevice& d,
    std::optional<svc::PlayerIndex> player,
    svc::InputGates gates
) noexcept {
    if (!player)
        return false;
    const infra::OptRef<PlayerAutofire> slot = players_.find(*player);
    if (!slot)
        return false;
    PlayerAutofire& p = *slot;
    const PlayerHand hand = hand_of_(d);
    HandAutofire& h = p.hands[hand];
    const svc::input::DeviceReport& r = d.report();
    note_fires_(h, r.fires);
    const JoyMask pressed = r.buttons.without(h.seen);
    const JoyMask released = h.seen.without(r.buttons);
    h.seen = r.buttons;
    note_presses_(h, pressed);
    const bool makes = r.osd_makes != 0;
    const bool breaks = r.osd_breaks != 0;

    const JoyMask own = d.osd_combo_buttons();
    if (!makes && !breaks) {
        if (!released.without(own).empty())
            p.last = {};
        if (const JoyMask saved = pressed.without(own); !saved.empty()) {
            p.last = saved;
            p.last_hand = hand;
            p.last_since = frame_;
        }
    }
    bool took = false;
    if (makes && step_(p, gates)) {
        p.toggle_taken = true;
        took = true;
    }
    if (breaks && p.toggle_taken) {
        p.toggle_taken = false;
        took = true;
    }
    return took;
}

void Autofire::on_gone(
    const svc::input::InputDevice& d,
    std::optional<svc::PlayerIndex> player
) noexcept {
    if (!player)
        return;
    const infra::OptRef<PlayerAutofire> slot = players_.find(*player);
    if (!slot)
        return;
    const PlayerHand hand = hand_of_(d);
    HandAutofire& h = slot->hands[hand];
    h.seen = {};
    h.fires = {};
    if (slot->last_hand == hand)
        slot->last = {};
}

void Autofire::tick() noexcept {
    const AutofireFrame before = frame_;
    if (frames_ && frames_reader_.take_if_changed(*frames_, frame_scratch_))
        take_core_(frame_scratch_);
    const AutofireFrame on_clock = frame_on_clock_(clock_.now());
    if (!core_paced_ && on_clock > clock_mark_)
        frame_ += on_clock - clock_mark_;
    clock_mark_ = on_clock;
    owed_ = frame_ != before && pulse_moved_(before);
}

proto::PadMasks Autofire::split(svc::PlayerIndex player, JoyMask held) const noexcept {
    JoyMask rated{};
    JoyMask pressed{};
    JoyMask unrated{};
    for (const HandAutofire& h : players_[player].hands) {
        const Phase phase = phase_(h, frame_);
        rated = rated.with(phase.rated);
        pressed = pressed.with(phase.pressed);
        unrated = unrated.with(h.seen.without(phase.rated));
    }
    const JoyMask plain = held.without(rated.without(unrated));
    return proto::PadMasks{plain, held.only(pressed).without(plain)};
}

infra::ParkTimeout Autofire::bound() const noexcept {
    if (!pulsing_())
        return infra::kForever;
    const std::chrono::nanoseconds at = os::since_boot(clock_.now());
    const FramePeriod edge = std::chrono::floor<FramePeriod>(at) + FramePeriod{1};
    return infra::park_timeout_for(
        std::chrono::ceil<std::chrono::nanoseconds>(edge) - at,
        kFrameBound
    );
}

void Autofire::reset() noexcept {
    for (PlayerAutofire& p : players_) {
        for (HandAutofire& h : p.hands)
            h.rows = {};
    }
}

std::optional<svc::input::InputNotice> Autofire::take_notice() noexcept {
    return std::exchange(notice_, std::nullopt);
}

PlayerHand Autofire::hand_of_(const svc::input::InputDevice& d) noexcept {
    return svc::input::quirk_traits(d.quirk()).pdsp ? kDialHand : kPadHand;
}

Autofire::Phase Autofire::phase_(const HandAutofire& h, AutofireFrame at) const noexcept {
    Phase out{};
    for (const RatedButtons& row : h.rated()) {
        if (row.rate.is_off())
            continue;
        out.rated = out.rated.with(row.bits);
        if (rules_.rates.at(row.rate).fires_on(at - row.since))
            out.pressed = out.pressed.with(row.bits);
    }
    for (const HeldFireSince& held : h.held()) {
        if (held.fire.rate.is_off())
            continue;
        out.rated = out.rated.with(held.fire.bits);
        if (rules_.rates.at(held.fire.rate).fires_on(at - held.since))
            out.pressed = out.pressed.with(held.fire.bits);
    }
    return out;
}

bool Autofire::pulse_moved_(AutofireFrame before) const noexcept {
    for (const PlayerAutofire& p : players_) {
        for (const HandAutofire& h : p.hands) {
            const JoyMask was = h.seen.only(phase_(h, before).pressed);
            const JoyMask now = h.seen.only(phase_(h, frame_).pressed);
            if (was != now)
                return true;
        }
    }
    return false;
}

bool Autofire::pulsing_() const noexcept {
    for (const PlayerAutofire& p : players_) {
        for (const HandAutofire& h : p.hands) {
            if (h.seen.any(phase_(h, frame_).rated))
                return true;
        }
    }
    return false;
}

void Autofire::take_core_(const CoreFrameRecord& r) noexcept {
    if (!r.supported) {
        core_paced_ = false;
        return;
    }
    const AutofireFrame now{r.core_frame};
    if (core_paced_ && r.epoch == core_epoch_ && now > core_mark_)
        frame_ += now - core_mark_;
    core_paced_ = true;
    core_epoch_ = r.epoch;
    core_mark_ = now;
}

void Autofire::note_fires_(HandAutofire& h, const svc::input::HeldFires& fires) const noexcept {
    decltype(h.fires) next{};
    auto slot = next.begin();
    for (const svc::input::HeldFire& f : fires.listed()) {
        if (f.bits.empty())
            continue;
        AutofireFrame since = frame_;
        for (const HeldFireSince& old : h.held()) {
            if (old.fire == f)
                since = old.since;
        }
        *slot++ = HeldFireSince{f, since};
    }
    h.fires = next;
}

void Autofire::note_presses_(HandAutofire& h, JoyMask pressed) const noexcept {
    if (pressed.empty())
        return;
    for (RatedButtons& row : h.rated()) {
        if (row.bits.any(pressed))
            row.since = frame_;
    }
}

bool Autofire::step_(PlayerAutofire& p, svc::InputGates gates) noexcept {
    if (gates.osd_visible || rules_.disabled || p.last.empty())
        return false;
    if (!rules_.on_directions && p.last.any(kDirections))
        return false;

    HandAutofire& h = p.hands[p.last_hand];
    std::optional<AutofireRateIndex> locked{};
    for (const HeldFireSince& held : h.held()) {
        if (held.fire.bits.any(p.last))
            locked = held.fire.rate;
    }
    const AutofireRateIndex rate = locked ? *locked : step_row_(h, p.last, p.last_since);
    notice_ = notice_of_(p.last, rate);
    return true;
}

AutofireRateIndex Autofire::step_row_(
    HandAutofire& h,
    JoyMask bits,
    AutofireFrame since
) const noexcept {
    for (RatedButtons& row : h.rows) {
        if (row.listed() && row.bits != bits)
            continue;
        if (!row.listed())
            row = RatedButtons{bits, AutofireRateIndex{}, since};
        row.rate = rules_.rates.next(row.rate);
        return row.rate;
    }
    return AutofireRateIndex{};
}

svc::input::InputNotice Autofire::notice_of_(JoyMask bits, AutofireRateIndex rate) const noexcept {
    svc::input::InputNotice n{.kind = svc::input::InputNoticeKind::Autofire};
    for (const BitName& dir : kDirectionNames) {
        if (!bits.any(dir.bit))
            continue;
        (void)n.text.append(dir.name);
        (void)n.text.append(kDirectionEnd);
    }

    for (proto::JoyButton b{}; b != proto::kJoyButtonEnd; b = b.next()) {
        if (!bits.any(b.mask()))
            continue;
        (void)n.text.append(kButtonWord);
        (void)n.text.append(b.number().view());
        (void)n.text.append(kButtonEnd);
    }
    if (rate.is_off()) {
        (void)n.text.append(kRateOff);
    } else {
        (void)n.text.append(kRateOn);
        (void)n.text.append(rules_.rates.at(rate).label.view());
    }
    return n;
}

AutofireFrame Autofire::frame_on_clock_(os::RawMonotonicClock::time_point at) noexcept {
    const FramePeriod frames = std::chrono::floor<FramePeriod>(os::since_boot(at));
    return AutofireFrame{frames.count()};
}

}
