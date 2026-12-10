// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_serial_plan.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <iterator>
#include <span>

#include "app/hd/row_marks.h"
#include "app/recents/ui_write_lane.h"
#include "app/uart_mode.h"
#include "app/uart_mode_facts.h"
#include "infra/affine.h"
#include "infra/indexed_span.h"
#include "infra/message_sum.h"
#include "infra/opt_ref.h"
#include "ui/core_port.h"
#include "ui/hd_plan_inputs.h"
#include "ui/page_context.h"

namespace mister::ui {
namespace {

using app::MidiLinkMode;
using app::UartMode;
using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;
using Mark = app::hd::RowMarks::Mark;

constexpr std::array kModeRing{
    UartMode::None,
    UartMode::Ppp,
    UartMode::Console,
    UartMode::Midi,
    UartMode::Modem,
    UartMode::Udp,
    UartMode::Sni
};

constexpr std::array kLinkRing{MidiLinkMode::Tcp, MidiLinkMode::UdpAlt, MidiLinkMode::UsbSer};

enum class MidiRoute : std::uint8_t { Local, Usb, Udp };
constexpr std::array kRouteRing{MidiRoute::Local, MidiRoute::Usb, MidiRoute::Udp};

constexpr MidiRoute route_of(MidiLinkMode m) noexcept {
    switch (m) {
        case MidiLinkMode::UsbMidi:
            return MidiRoute::Usb;
        case MidiLinkMode::Udp:
            return MidiRoute::Udp;
        case MidiLinkMode::FSynth:
        case MidiLinkMode::Munt:
        case MidiLinkMode::Tcp:
        case MidiLinkMode::UdpAlt:
        case MidiLinkMode::UsbSer:
            return MidiRoute::Local;
    }
    return MidiRoute::Local;
}

constexpr MidiLinkMode link_of(MidiRoute r) noexcept {
    switch (r) {
        case MidiRoute::Usb:
            return MidiLinkMode::UsbMidi;
        case MidiRoute::Udp:
            return MidiLinkMode::Udp;
        case MidiRoute::Local:
            return MidiLinkMode::FSynth;
    }
    return MidiLinkMode::FSynth;
}

constexpr std::string_view mode_text(UartMode m) noexcept {
    switch (m) {
        case UartMode::None:
            return "None";
        case UartMode::Ppp:
            return "PPP";
        case UartMode::Console:
            return "Console";
        case UartMode::Midi:
            return "MIDI";
        case UartMode::Modem:
            return "Modem";
        case UartMode::Udp:
            return "UDP";
        case UartMode::Sni:
            return "SNI";
    }
    return "None";
}

constexpr std::string_view link_text(MidiLinkMode m) noexcept {
    switch (m) {
        case MidiLinkMode::UdpAlt:
            return "UDP";
        case MidiLinkMode::UsbSer:
            return "USB serial";
        case MidiLinkMode::FSynth:
        case MidiLinkMode::Munt:
        case MidiLinkMode::UsbMidi:
        case MidiLinkMode::Udp:
        case MidiLinkMode::Tcp:
            return "TCP";
    }
    return "TCP";
}

constexpr std::string_view route_text(MidiRoute r) noexcept {
    switch (r) {
        case MidiRoute::Local:
            return "Local";
        case MidiRoute::Usb:
            return "USB";
        case MidiRoute::Udp:
            return "UDP";
    }
    return "Local";
}

UartMode normal_mode(UartMode stored) noexcept {
    const UartMode m = app::masked_mode(stored);
    return std::ranges::find(kModeRing, m) != kModeRing.end() ? m : UartMode::None;
}

std::span<const cores::BaudRate> offered(const app::BaudTable& table) noexcept {
    const auto end = std::ranges::find(table.speed, cores::BaudRate{});
    return {table.speed.begin(), end};
}

using SpeedPick = HdSerialPlan::SpeedPick;
using SpeedCount = HdSerialPlan::SpeedCount;

class SpeedList {
public:
    explicit SpeedList(std::span<const cores::BaudRate> speeds) noexcept : v_(speeds) {}

    [[nodiscard]] bool empty() const noexcept { return v_.empty(); }

    [[nodiscard]] SpeedPick place_of(cores::BaudRate want) const noexcept {
        const SpeedPick end = infra::affine::end_of<SpeedPick>(v_.size());
        for (SpeedPick p{}; p < end; p += SpeedCount{1}) {
            if (v_[p] == want)
                return p;
        }
        return SpeedPick{};
    }

    [[nodiscard]] cores::BaudRate at(SpeedPick place) const noexcept {
        const infra::OptRef<const cores::BaudRate> speed = v_.find(place);
        return speed ? *speed : cores::BaudRate{};
    }

    [[nodiscard]] SpeedPick step(SpeedPick place, CycleDir dir) const noexcept {
        return place.stepped(dir, v_.size());
    }

private:
    infra::IndexedSpan<const cores::BaudRate, SpeedPick> v_;
};

template <class T, std::size_t N>
T ring_next(const std::array<T, N>& ring, T value, CycleDir dir) noexcept {
    auto at = std::ranges::find(ring, value);
    if (at == ring.end())
        at = ring.begin();
    if (dir == CycleDir::Next)
        return std::next(at) == ring.end() ? ring.front() : *std::next(at);
    return at == ring.begin() ? ring.back() : *std::prev(at);
}

struct CardWrite {
    std::string_view name;
    std::span<const std::byte> bytes;
};

}

HdSerialPlan::HdSerialPlan(const HdPlanInputs& in) : ctx_(in.ctx) {
    TASTY_SEAT_BODY(HdSerialPlan);
    constexpr auto kFields = std::to_array<Field>(
        {Field::Connection,
         Field::Link,
         Field::MidiLink,
         Field::Synth,
         Field::UartSpeed,
         Field::MidiSpeed,
         Field::LinkSpeed,
         Field::Save}
    );
    static_assert(kFields.size() == infra::ordinal(Field::Count), "every field has its row");
    rows_.reserve(kFields.size());
    for (const Field f : kFields)
        rows_.emplace_back(*this, f);
    refs_.reserve(kFields.size());
    for (FieldRow& r : rows_)
        refs_.emplace_back(r);
    adopt_();
}

PageId HdSerialPlan::id() const {
    TASTY_SEAT_BODY(HdSerialPlan);
    return PageId::Uart;
}

std::string_view HdSerialPlan::title() const {
    TASTY_SEAT_BODY(HdSerialPlan);
    return "Serial & MIDI";
}

std::span<const std::reference_wrapper<IRow>> HdSerialPlan::rows() const {
    TASTY_SEAT_BODY(HdSerialPlan);
    return refs_;
}

infra::Tally HdSerialPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdSerialPlan);
    return refusals_;
}

Footnote HdSerialPlan::footnote(const IRow&) const {
    TASTY_SEAT_BODY(HdSerialPlan);
    Footnote note{};
    (void)note.help.assign("Changes take effect when the core next loads.");
    if (save_state_ == SaveState::Refused)
        (void)note.banner.assign("Not saved: the card write was refused.");
    return note;
}

Transition HdSerialPlan::on_tick() {
    TASTY_SEAT_BODY(HdSerialPlan);
    adopt_();
    return Transition{};
}

HdSerialPlan::SpeedPick HdSerialPlan::pick_of_(const Edit& e, Field f) noexcept {
    switch (f) {
        case Field::UartSpeed:
            return e.uart;
        case Field::MidiSpeed:
            return e.midi;
        case Field::LinkSpeed:
            return e.link;
        case Field::Connection:
        case Field::Link:
        case Field::MidiLink:
        case Field::Synth:
        case Field::Save:
        case Field::Count:
            return SpeedPick{};
    }
    return SpeedPick{};
}

HdSerialPlan::SpeedPick& HdSerialPlan::pick_(Field f) noexcept {
    switch (f) {
        case Field::MidiSpeed:
            return edit_.midi;
        case Field::LinkSpeed:
            return edit_.link;
        case Field::UartSpeed:
        case Field::Connection:
        case Field::Link:
        case Field::MidiLink:
        case Field::Synth:
        case Field::Save:
        case Field::Count:
            return edit_.uart;
    }
    return edit_.uart;
}

HdSerialPlan::Edit HdSerialPlan::edit_of_(const app::UartBinding& binding) noexcept {
    Edit e{};
    const app::UartPersist stored = binding.persist();
    e.pair = app::clamp_uart_modes(app::UartPersist{normal_mode(stored.mode), stored.midilink});
    e.uart = SpeedList{offered(binding.uart())}.place_of(binding.picks().uart);
    e.midi = SpeedList{offered(binding.midi())}.place_of(binding.picks().midi);
    e.link = SpeedList{app::kMlinkSpeeds}.place_of(binding.picks().mlink);
    return e;
}

bool HdSerialPlan::capable_() const noexcept {
    return seen_ && !seen_->core.empty() && seen_->binding.capable();
}

void HdSerialPlan::adopt_() {
    if (!ctx_.core)
        return;
    const std::optional<app::UartView>& live = ctx_.core->uart();
    if (!live)
        return;
    if (seen_
        && seen_->core == live->core
        && std::ranges::equal(seen_->binding.image(), live->binding.image()))
        return;
    seen_ = *live;
    bound_ = edit_of_(seen_->binding);
    edit_ = bound_;
    saved_ = bound_;
    save_state_ = SaveState::Idle;
}

std::span<const cores::BaudRate> HdSerialPlan::speeds_(Field f) const noexcept {
    if (!seen_)
        return {};
    switch (f) {
        case Field::UartSpeed:
            return offered(seen_->binding.uart());
        case Field::MidiSpeed:
            return offered(seen_->binding.midi());
        case Field::LinkSpeed:
            return std::span<const cores::BaudRate>{app::kMlinkSpeeds};
        case Field::Connection:
        case Field::Link:
        case Field::MidiLink:
        case Field::Synth:
        case Field::Save:
        case Field::Count:
            return {};
    }
    return {};
}

bool HdSerialPlan::shown_(Field f) const noexcept {
    if (!capable_())
        return false;
    const UartMode m = edit_.pair.mode;
    const bool midi = m == UartMode::Midi;
    switch (f) {
        case Field::Connection:
        case Field::Save:
            return true;
        case Field::Link:
            return m == UartMode::Modem;
        case Field::MidiLink:
            return midi;
        case Field::Synth:
            return midi && route_of(edit_.pair.midilink) == MidiRoute::Local;
        case Field::UartSpeed:
            return m != UartMode::None
                && app::uart_mode_facts(m).space == app::BaudSpace::Uart
                && !speeds_(f).empty();
        case Field::MidiSpeed:
            return midi && !speeds_(f).empty();
        case Field::LinkSpeed:
            return app::uart_mode_facts(m).space == app::BaudSpace::Mlink;
        case Field::Count:
            return false;
    }
    return false;
}

bool HdSerialPlan::mode_allowed_(UartMode m) const noexcept {
    switch (m) {
        case UartMode::None:
        case UartMode::Ppp:
        case UartMode::Console:
        case UartMode::Midi:
        case UartMode::Modem:
            return true;
        case UartMode::Udp:
        case UartMode::Sni:
            return edit_.pair.mode == m || bound_.pair.mode == m;
    }
    return false;
}

bool HdSerialPlan::differs_(Field f) const noexcept {
    switch (f) {
        case Field::Connection:
            return edit_.pair.mode != bound_.pair.mode;
        case Field::Link:
        case Field::Synth:
            return edit_.pair.midilink != bound_.pair.midilink;
        case Field::MidiLink:
            return route_of(edit_.pair.midilink) != route_of(bound_.pair.midilink);
        case Field::UartSpeed:
        case Field::MidiSpeed:
        case Field::LinkSpeed:
            return pick_of_(edit_, f) != pick_of_(bound_, f);
        case Field::Save:
        case Field::Count:
            return false;
    }
    return false;
}

Row HdSerialPlan::describe_(Field f) const {
    if (f == Field::Save)
        return save_row_();
    Row r{};
    r.kind = RowKind::Value;
    r.steps = true;
    if (differs_(f))
        r.marks = r.marks.with(Mark::NextCore);
    switch (f) {
        case Field::Connection:
            (void)r.label.assign("Connection");
            (void)r.value.assign(mode_text(edit_.pair.mode));
            break;
        case Field::Link:
            (void)r.label.assign("Link");
            (void)r.value.assign(link_text(edit_.pair.midilink));
            break;
        case Field::MidiLink:
            (void)r.label.assign("MIDI link");
            (void)r.value.assign(route_text(route_of(edit_.pair.midilink)));
            break;
        case Field::Synth:
            (void)r.label.assign("MIDI synth");
            (void)r.value.assign(
                edit_.pair.midilink == MidiLinkMode::Munt ? std::string_view{"MUNT"}
                                                          : std::string_view{"FluidSynth"}
            );
            break;
        case Field::UartSpeed:
            (void)r.label.assign("UART speed");
            (void)r.value.assign(SpeedList{speeds_(f)}.at(edit_.uart).text().view());
            break;
        case Field::MidiSpeed:
            (void)r.label.assign("MIDI speed");
            (void)r.value.assign(SpeedList{speeds_(f)}.at(edit_.midi).text().view());
            break;
        case Field::LinkSpeed:
            (void)r.label.assign("Link speed");
            (void)r.value.assign(SpeedList{speeds_(f)}.at(edit_.link).text().view());
            break;
        case Field::Save:
        case Field::Count:
            break;
    }
    return r;
}

Row HdSerialPlan::save_row_() const {
    Row r{};
    r.kind = RowKind::Action;
    (void)r.label.assign("Save");
    bool refused = save_state_ == SaveState::Refused;
    if (save_state_ == SaveState::Armed && ctx_.writes) {
        if (ctx_.writes->in_flight() > 0) {
            (void)r.value.assign("Saving...");
        } else if (ctx_.writes->failures() != armed_failures_) {
            refused = true;
        } else {
            (void)r.value.assign("Saved");
        }
    } else if (!refused && edit_ != saved_) {
        (void)r.value.assign("Unsaved");
    }
    if (refused) {
        (void)r.value.assign("Not saved");
        r.marks = r.marks.with(Mark::NotSaved);
    }
    return r;
}

void HdSerialPlan::step_(Field f, CycleDir dir) {
    if (!capable_())
        return;
    save_state_ = SaveState::Idle;
    switch (f) {
        case Field::Connection: {
            UartMode mode = edit_.pair.mode;
            do {
                mode = ring_next(kModeRing, mode, dir);
            } while (!mode_allowed_(mode));
            edit_.pair.mode = mode;
            edit_.pair = app::clamp_uart_modes(edit_.pair);
            break;
        }
        case Field::Link: {
            MidiLinkMode link = edit_.pair.midilink;
            do {
                link = ring_next(kLinkRing, link, dir);
            } while (link == MidiLinkMode::UsbSer
                     && !seen_->binding.usb_ser()
                     && bound_.pair.midilink != MidiLinkMode::UsbSer);
            edit_.pair.midilink = link;
            break;
        }
        case Field::MidiLink: {
            MidiRoute route = route_of(edit_.pair.midilink);
            do {
                route = ring_next(kRouteRing, route, dir);
            } while (route == MidiRoute::Usb
                     && !seen_->binding.usb_ser()
                     && route_of(bound_.pair.midilink) != MidiRoute::Usb);
            edit_.pair.midilink = link_of(route);
            break;
        }
        case Field::Synth:
            edit_.pair.midilink = edit_.pair.midilink == MidiLinkMode::Munt ? MidiLinkMode::FSynth
                                                                            : MidiLinkMode::Munt;
            break;
        case Field::UartSpeed:
        case Field::MidiSpeed:
        case Field::LinkSpeed: {
            const SpeedList list{speeds_(f)};
            if (!list.empty())
                pick_(f) = list.step(pick_(f), dir);
            break;
        }
        case Field::Save:
        case Field::Count:
            break;
    }
}

Transition HdSerialPlan::save_() {
    save_state_ = SaveState::Refused;
    if (!capable_() || !ctx_.writes) {
        refusals_.add();
        return Transition{};
    }
    app::recents::UiWriteLane& lane = *ctx_.writes;
    const auto mode_name = app::UartBinding::Files::mode_name(seen_->core.view());
    const auto speeds_name = app::UartBinding::Files::speeds_name(seen_->core.view());
    if (!mode_name || !speeds_name) {
        refusals_.add();
        return Transition{};
    }
    const auto mode_bytes = app::UartBinding::Files::mode_to_card(edit_.pair);
    const app::UartBinding::SpeedsFile speeds{
        SpeedList{speeds_(Field::UartSpeed)}.at(edit_.uart),
        SpeedList{speeds_(Field::MidiSpeed)}.at(edit_.midi),
        SpeedList{speeds_(Field::LinkSpeed)}.at(edit_.link)
    };
    const auto speed_bytes = speeds.to_card();
    const std::array writes{
        CardWrite{mode_name->view(), std::as_bytes(std::span<const std::uint8_t>{mode_bytes})},
        CardWrite{speeds_name->view(), std::as_bytes(std::span<const std::uint8_t>{speed_bytes})}
    };
    if (lane.in_flight() + writes.size() > app::recents::UiWriteLane::kDepth) {
        refusals_.add();
        return Transition{};
    }
    const bool armed = std::ranges::all_of(writes, [&](const CardWrite& w) {
        return lane.arm(w.name, w.bytes).has_value();
    });
    if (!armed) {
        refusals_.add();
        return Transition{};
    }
    saved_ = edit_;
    armed_failures_ = lane.failures();
    save_state_ = SaveState::Armed;
    return Transition{};
}

bool HdSerialPlan::FieldRow::shown() const {
    TASTY_SEAT_BODY(FieldRow);
    return plan_.shown_(field_);
}

std::optional<RowKey> HdSerialPlan::FieldRow::key() const {
    TASTY_SEAT_BODY(FieldRow);
    if (field_ == Field::Save)
        return RowKey::save();
    return std::nullopt;
}

Row HdSerialPlan::FieldRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(FieldRow);
    return plan_.describe_(field_);
}

Transition HdSerialPlan::FieldRow::select(const RowCx&) {
    TASTY_SEAT_BODY(FieldRow);
    if (field_ == Field::Save)
        return plan_.save_();
    plan_.step_(field_, CycleDir::Next);
    return Transition{};
}

Transition HdSerialPlan::FieldRow::step(CycleDir dir, const RowCx&) {
    TASTY_SEAT_BODY(FieldRow);
    if (field_ != Field::Save)
        plan_.step_(field_, dir);
    return Transition{};
}

}
