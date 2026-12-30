// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_serial_plan.h"

#include <algorithm>
#include <array>
#include <iterator>
#include <span>

#include "app/hd/row_marks.h"
#include "app/mt32_usb_desk.h"
#include "app/recents/ui_write_lane.h"
#include "app/uart_mode_facts.h"
#include "infra/message_sum.h"
#include "ui/core_port.h"
#include "ui/hd_plan_inputs.h"
#include "ui/missing_tool.h"
#include "ui/page_context.h"
#include "ui/serial_save.h"
#include "ui/uart_steps.h"

namespace mister::ui {
namespace {

using app::MidiLinkMode;
using app::UartMode;
using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;
using Mark = app::hd::RowMarks::Mark;
using Mt32Item = Mt32UsbRows::Item;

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

template <class T, std::size_t N>
T ring_next(const std::array<T, N>& ring, T value, CycleDir dir) noexcept {
    auto at = std::ranges::find(ring, value);
    if (at == ring.end())
        at = ring.begin();
    if (dir == CycleDir::Next)
        return std::next(at) == ring.end() ? ring.front() : *std::next(at);
    return at == ring.begin() ? ring.back() : *std::prev(at);
}

}

HdSerialPlan::HdSerialPlan(const HdPlanInputs& in) {
    TASTY_SEAT_BODY(HdSerialPlan);
    static constexpr auto kFields = std::to_array<HdSerialState::Field>(
        {HdSerialState::Field::Connection,
         HdSerialState::Field::Link,
         HdSerialState::Field::MidiLink,
         HdSerialState::Field::Synth,
         HdSerialState::Field::Mt32Control,
         HdSerialState::Field::Mt32Synth,
         HdSerialState::Field::Mt32Rom,
         HdSerialState::Field::Mt32Font,
         HdSerialState::Field::Mt32Stereo,
         HdSerialState::Field::Mt32Reboot,
         HdSerialState::Field::UartSpeed,
         HdSerialState::Field::MidiSpeed,
         HdSerialState::Field::LinkSpeed,
         HdSerialState::Field::Save}
    );
    static_assert(
        kFields.size() == infra::ordinal(HdSerialState::Field::Count),
        "every field has its row"
    );

    static_assert(
        [] {
            for (std::size_t i = 0; i < kFields.size(); ++i)
                if (infra::ordinal(kFields[i]) != i)
                    return false;
            return true;
        }(),
        "the rows are the fields in order"
    );
    for (const HdSerialState::Field f : kFields)
        list_.add(std::make_unique<HdSerialState::FieldRow>(f));
    state_.adopt_(in.at);
}

PageId HdSerialPlan::id() const {
    TASTY_SEAT_BODY(HdSerialPlan);
    return PageId::Uart;
}

std::string_view HdSerialPlan::title() const {
    TASTY_SEAT_BODY(HdSerialPlan);
    return "Serial & MIDI";
}

infra::Tally HdSerialPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdSerialPlan);
    return state_.refusals_;
}

Footnote HdSerialPlan::row_footnote(RowIndex i, const PageView& at) const {
    TASTY_SEAT_BODY(HdSerialPlan);
    const bool acts_now = RowCount{infra::ordinal(HdSerialState::Field::Count)}.contains(i)
        && HdSerialState::mt32_item_(i.enumerator<HdSerialState::Field>()).has_value();
    Footnote note{};
    (void)note.help.assign(
        acts_now ? "Applies now. Save keeps it for this core."
                 : "Changes take effect when the core next loads."
    );
    if (acts_now && !at.ctx.sys.tools.has(app::ImageTool::MlinkUtil))
        (void)note.help.assign(missing_tool_help(app::ImageTool::MlinkUtil));
    if (state_.save_state_ == HdSerialState::SaveState::Refused)
        (void)note.banner.assign("Not saved: the card write was refused.");
    return note;
}

Transition HdSerialPlan::on_tick(PageCall& at) {
    TASTY_SEAT_BODY(HdSerialPlan);
    state_.adopt_(at);
    return Transition{};
}

SpeedList::Pick HdSerialState::pick_of_(const Edit& e, Field f) noexcept {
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
        case Field::Mt32Control:
        case Field::Mt32Synth:
        case Field::Mt32Rom:
        case Field::Mt32Font:
        case Field::Mt32Stereo:
        case Field::Mt32Reboot:
        case Field::Save:
        case Field::Count:
            return SpeedPick{};
    }
    return SpeedPick{};
}

SpeedList::Pick& HdSerialState::pick_(Field f) noexcept {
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
        case Field::Mt32Control:
        case Field::Mt32Synth:
        case Field::Mt32Rom:
        case Field::Mt32Font:
        case Field::Mt32Stereo:
        case Field::Mt32Reboot:
        case Field::Save:
        case Field::Count:
            return edit_.uart;
    }
    return edit_.uart;
}

HdSerialState::Edit HdSerialState::edit_of_(const app::UartView& view) noexcept {
    Edit e{};
    const app::UartPersist stored = view.binding.persist();
    const app::UartBinding::Picks& picks = view.binding.picks();
    e.pair = app::clamp_uart_modes(
        app::UartPersist{app::listed_mode(stored.mode), stored.midilink}
    );
    e.uart = SpeedList{view.uart}.place_of(picks.uart);
    e.midi = SpeedList{view.midi}.place_of(picks.midi);
    e.link = SpeedList{app::kMlinkMenu}.place_of(picks.mlink);
    return e;
}

void HdSerialState::adopt_(PageCall& at) {
    const std::optional<app::UartView>& live = at.ctx.core.uart();
    if (!live)
        return;
    if (seen_
        && seen_->core == live->core
        && std::ranges::equal(seen_->binding.image(), live->binding.image()))
        return;
    seen_ = *live;
    bound_ = edit_of_(*seen_);
    edit_ = bound_;
    saved_ = bound_;
    save_state_ = SaveState::Idle;
}

SpeedList HdSerialState::speeds_(Field f) const noexcept {
    if (!seen_)
        return {};
    switch (f) {
        case Field::UartSpeed:
            return SpeedList{seen_->uart};
        case Field::MidiSpeed:
            return SpeedList{seen_->midi};
        case Field::LinkSpeed:
            return SpeedList{app::kMlinkMenu};
        case Field::Connection:
        case Field::Link:
        case Field::MidiLink:
        case Field::Synth:
        case Field::Mt32Control:
        case Field::Mt32Synth:
        case Field::Mt32Rom:
        case Field::Mt32Font:
        case Field::Mt32Stereo:
        case Field::Mt32Reboot:
        case Field::Save:
        case Field::Count:
            return {};
    }
    return {};
}

bool HdSerialState::shown_(Field f, const PageView& at) const noexcept {
    if (!capable_())
        return false;

    if (const std::optional<Mt32Item> item = mt32_item_(f))
        return at.ctx.mt32 && at.ctx.mt32->usb_midi() && Mt32UsbRows{at.ctx.mt32}.offered(*item);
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
        case Field::Mt32Control:
        case Field::Mt32Synth:
        case Field::Mt32Rom:
        case Field::Mt32Font:
        case Field::Mt32Stereo:
        case Field::Mt32Reboot:
        case Field::Count:
            return false;
    }
    return false;
}

bool HdSerialState::mode_allowed_(UartMode m) const noexcept {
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

bool HdSerialState::differs_(Field f) const noexcept {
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
        case Field::Mt32Control:
        case Field::Mt32Synth:
        case Field::Mt32Rom:
        case Field::Mt32Font:
        case Field::Mt32Stereo:
        case Field::Mt32Reboot:
        case Field::Save:
        case Field::Count:
            return false;
    }
    return false;
}

std::optional<Mt32Item> HdSerialState::mt32_item_(Field f) noexcept {
    switch (f) {
        case Field::Mt32Control:
            return Mt32Item::Enable;
        case Field::Mt32Synth:
            return Mt32Item::Synth;
        case Field::Mt32Rom:
            return Mt32Item::Rom;
        case Field::Mt32Font:
            return Mt32Item::Soundfont;
        case Field::Mt32Stereo:
            return Mt32Item::Stereo;
        case Field::Mt32Reboot:
            return Mt32Item::Reboot;
        case Field::Connection:
        case Field::Link:
        case Field::MidiLink:
        case Field::Synth:
        case Field::UartSpeed:
        case Field::MidiSpeed:
        case Field::LinkSpeed:
        case Field::Save:
        case Field::Count:
            return std::nullopt;
    }
    return std::nullopt;
}

Row HdSerialState::mt32_describe_(Mt32Item item, const PageView& at) const {
    Row r{};
    if (!at.ctx.mt32)
        return r;
    const app::Mt32UsbDesk& desk = *at.ctx.mt32;
    r.kind = RowKind::Value;
    r.steps = true;
    switch (item) {
        case Mt32Item::Enable:
            r.steps = false;
            (void)r.label.assign("mt32-pi USB control");
            (void)r.value.assign(desk.enabled() ? "On" : "Off");
            break;
        case Mt32Item::Synth:
            (void)r.label.assign("mt32-pi synth");
            (void)r.value.assign(mt32_synth_name(desk.synth()));
            break;
        case Mt32Item::Rom:
            (void)r.label.assign("Munt ROM");
            (void)r.value.assign(mt32_rom_name(desk.rom()));
            break;
        case Mt32Item::Soundfont:
            (void)r.label.assign("SoundFont");
            (void)r.value.assign(desk.soundfont().text().c_str());
            break;
        case Mt32Item::Stereo:
            (void)r.label.assign("Reversed stereo");
            (void)r.value.assign(desk.reversed_stereo() ? "On" : "Off");
            break;
        case Mt32Item::Reboot:
            r.kind = RowKind::Action;
            r.steps = false;
            (void)r.label.assign("Reboot mt32-pi");
            break;
        case Mt32Item::Back:
        case Mt32Item::kCount:
            break;
    }
    return r;
}

Row HdSerialState::describe_(Field f, const PageView& at) const {
    if (f == Field::Save)
        return save_row_(at);
    if (const std::optional<Mt32Item> item = mt32_item_(f)) {
        Row control = mt32_describe_(*item, at);
        control.enabled = at.ctx.sys.tools.has(app::ImageTool::MlinkUtil);
        return control;
    }
    Row r{};
    r.kind = RowKind::Value;
    r.steps = true;
    if (differs_(f))
        r.marks = r.marks.with(Mark::NextCore);
    switch (f) {
        case Field::Connection:
            (void)r.label.assign("Connection");
            (void)r.value.assign(uart_mode_name(edit_.pair.mode));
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
            (void)r.value.assign(speeds_(f).at(edit_.uart).text().view());
            break;
        case Field::MidiSpeed:
            (void)r.label.assign("MIDI speed");
            (void)r.value.assign(speeds_(f).at(edit_.midi).text().view());
            break;
        case Field::LinkSpeed:
            (void)r.label.assign("Link speed");
            (void)r.value.assign(speeds_(f).at(edit_.link).text().view());
            break;
        case Field::Mt32Control:
        case Field::Mt32Synth:
        case Field::Mt32Rom:
        case Field::Mt32Font:
        case Field::Mt32Stereo:
        case Field::Mt32Reboot:
        case Field::Save:
        case Field::Count:
            break;
    }
    return r;
}

Row HdSerialState::save_row_(const PageView& at) const {
    Row r{};
    r.kind = RowKind::Action;
    (void)r.label.assign("Save");
    bool refused = save_state_ == SaveState::Refused;
    if (save_state_ == SaveState::Armed && at.ctx.writes) {
        if (at.ctx.writes->in_flight() > 0) {
            (void)r.value.assign("Saving...");
        } else if (at.ctx.writes->failures() != armed_failures_) {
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

void HdSerialState::step_(Field f, CycleDir dir, PageCall& at) {
    if (!capable_())
        return;
    save_state_ = SaveState::Idle;
    if (const std::optional<Mt32Item> item = mt32_item_(f)) {

        if (!at.ctx.sys.tools.has(app::ImageTool::MlinkUtil)) {
            refusals_.add();
            return;
        }
        Mt32UsbRows{at.ctx.mt32}.act(
            *item,
            dir == CycleDir::Back ? app::Mt32Step::Back : app::Mt32Step::Next
        );
        return;
    }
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
            const SpeedList list = speeds_(f);
            if (!list.empty())
                pick_(f) = list.step(pick_(f), dir);
            break;
        }
        case Field::Mt32Control:
        case Field::Mt32Synth:
        case Field::Mt32Rom:
        case Field::Mt32Font:
        case Field::Mt32Stereo:
        case Field::Mt32Reboot:
        case Field::Save:
        case Field::Count:
            break;
    }
}

Transition HdSerialState::save_(PageCall& at) {
    save_state_ = SaveState::Refused;
    if (!capable_() || !at.ctx.writes) {
        refusals_.add();
        return Transition{};
    }
    app::recents::UiWriteLane& lane = *at.ctx.writes;
    const app::UartBinding::SpeedsFile speeds{
        speeds_(Field::UartSpeed).at(edit_.uart),
        speeds_(Field::MidiSpeed).at(edit_.midi),
        speeds_(Field::LinkSpeed).at(edit_.link)
    };
    if (!arm_serial_save(lane, seen_->core.view(), edit_.pair, speeds)) {
        refusals_.add();
        return Transition{};
    }

    if (at.ctx.mt32 && !at.ctx.mt32->save())
        return Transition{};
    saved_ = edit_;
    armed_failures_ = lane.failures();
    save_state_ = SaveState::Armed;
    return Transition{};
}

bool HdSerialState::FieldRow::shown(const HdSerialState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(FieldRow);
    return s.shown_(field_, cx.at);
}

std::optional<RowKey> HdSerialState::FieldRow::key() const {
    TASTY_SEAT_BODY(FieldRow);
    if (field_ == Field::Save)
        return RowKey::save();
    return std::nullopt;
}

Row HdSerialState::FieldRow::describe(const HdSerialState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(FieldRow);
    return s.describe_(field_, cx.at);
}

Transition HdSerialState::FieldRow::select(HdSerialState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(FieldRow);
    if (field_ == Field::Save)
        return s.save_(cx.at);
    s.step_(field_, CycleDir::Next, cx.at);
    return Transition{};
}

Transition HdSerialState::FieldRow::step(HdSerialState& s, CycleDir dir, const RowCx& cx) {
    TASTY_SEAT_BODY(FieldRow);
    if (field_ != Field::Save)
        s.step_(field_, dir, cx.at);
    return Transition{};
}

}
