// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/uart_page.h"

#include <array>
#include <optional>
#include <string>
#include <utility>

#include "app/mt32_usb_desk.h"
#include "app/process_integration.h"
#include "app/uart_binding.h"
#include "infra/message_sum.h"
#include "ui/browser_launch.h"
#include "ui/browser_session.h"
#include "ui/draw_classic.h"
#include "ui/options_keys.h"
#include "ui/osd_renderer.h"
#include "ui/page_context.h"
#include "ui/page_walk.h"
#include "ui/serial_save.h"
#include "ui/uart_steps.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

using app::MidiLinkMode;
using app::UartMode;
using Item = UartPage::Item;

constexpr std::string_view kExit = "            exit";

constexpr std::size_t kValueColumns = 10;
constexpr std::size_t kRouteColumns = 5;
constexpr std::size_t kSynthColumns = 6;

constexpr std::string_view kBaudRow = " Baud                      \x16";
constexpr std::size_t kBaudLabelAt = 6;
constexpr std::string_view kMt32Row = " mt32-pi Control          \x16";

std::string right_aligned(std::string_view text, std::size_t columns) {
    std::string s(columns > text.size() ? columns - text.size() : 0, ' ');
    return s.append(text);
}

std::string connection_text(UartMode m) {
    const std::string_view name = uart_mode_name(m);
    const bool padded = m < UartMode::Udp;
    return std::string{" Connection:      "}.append(
        padded ? right_aligned(name, kValueColumns) : std::string{name}
    );
}

constexpr std::string_view modem_link_name(MidiLinkMode m) noexcept {
    if (m == MidiLinkMode::UsbSer)
        return "USB Serial";
    return m == MidiLinkMode::UdpAlt ? "UDP" : "TCP";
}

constexpr std::string_view route_name(MidiLinkMode m) noexcept {
    switch (m) {
        case MidiLinkMode::FSynth:
        case MidiLinkMode::Munt:
            return "Local";
        case MidiLinkMode::UsbMidi:
        case MidiLinkMode::UsbSer:
            return "USB";
        case MidiLinkMode::Udp:
            return "UDP";
        case MidiLinkMode::Tcp:
        case MidiLinkMode::UdpAlt:
            return "-----";
    }
    return "-----";
}

constexpr bool local_route(MidiLinkMode m) noexcept {
    return m <= MidiLinkMode::Munt;
}

constexpr auto kItems = std::to_array<Item>(
    {Item::Connection,
     Item::Link,
     Item::MidiLink,
     Item::Synth,
     Item::Soundfont,
     Item::Baud,
     Item::Reset,
     Item::Save,
     Item::Exit}
);
static_assert(kItems.size() == infra::ordinal(Item::kCount), "every item is listed");

constexpr RowIndex row_of(Item item) noexcept {
    return RowIndex::truncating(infra::ordinal(item));
}

}

void UartPage::on_enter(PageContext& ctx) {
    TASTY_SEAT_BODY(UartPage);
    desk_.bind(ctx);
    browser_ = ctx.launches.browser;
    writes_ = ctx.writes;
    mt32_ = ctx.mt32;
    sel_ = Item::Connection;
}

bool UartPage::shown_(Item item) const noexcept {
    const app::UartPersist now = desk_.live();
    switch (item) {
        case Item::Connection:
        case Item::Save:
        case Item::Exit:
            return true;
        case Item::Link:
            return now.mode == UartMode::Modem;
        case Item::MidiLink:
            return now.mode == UartMode::Midi;
        case Item::Synth:
            return now.mode == UartMode::Midi
                && (local_route(now.midilink) || now.midilink == MidiLinkMode::UsbMidi);
        case Item::Soundfont:
            return now.mode == UartMode::Midi && local_route(now.midilink);
        case Item::Baud:
        case Item::Reset:
            return now.mode != UartMode::None;
        case Item::kCount:
            break;
    }
    return false;
}

MenuMask UartPage::mask() const {
    TASTY_SEAT_BODY(UartPage);
    MenuMask m{};
    for (const Item item : kItems)
        if (shown_(item))
            m = m.with(row_of(item));
    return m;
}

void UartPage::set_selection(RowIndex i) {
    TASTY_SEAT_BODY(UartPage);
    for (const Item item : kItems)
        if (row_of(item) == i)
            sel_ = item;
}

RowIndex UartPage::selection() const {
    TASTY_SEAT_BODY(UartPage);
    return row_of(sel_);
}

void UartPage::on_facts(const SystemFacts&, const SessionFacts&) {
    TASTY_SEAT_BODY(UartPage);
    if (shown_(sel_))
        return;
    set_selection(mask().next_after(selection()).value_or(row_of(Item::Exit)));
}

infra::Tally UartPage::refusals() const noexcept {
    TASTY_SEAT_BODY(UartPage);
    return desk_.refusals();
}

std::string UartPage::text_(Item item) const {
    const app::UartPersist now = desk_.live();
    switch (item) {
        case Item::Connection:
            return connection_text(now.mode);
        case Item::Link:
            return std::string{" Link:            "}.append(
                right_aligned(modem_link_name(now.midilink), kValueColumns)
            );
        case Item::MidiLink:
            return std::string{" MidiLink:             "}.append(
                right_aligned(route_name(now.midilink), kRouteColumns)
            );
        case Item::Synth:
            if (now.midilink == MidiLinkMode::UsbMidi)
                return std::string{kMt32Row};
            return std::string{" Type:                "}.append(
                right_aligned(now.midilink == MidiLinkMode::Munt ? "MUNT" : "FSYNTH", kSynthColumns)
            );
        case Item::Soundfont:
            return " Change Soundfont          \x16";
        case Item::Baud: {
            const std::string
                label = std::string{"("}.append(desk_.speeds().label_at(desk_.pick())).append(")");
            return std::string{kBaudRow}.replace(kBaudLabelAt, label.size(), label);
        }
        case Item::Reset:
            return " Reset UART connection";
        case Item::Save:
            return " Save";
        case Item::Exit:
            return std::string{kExit};
        case Item::kCount:
            break;
    }
    return {};
}

bool UartPage::walk(PageWalk& out) const {
    TASTY_SEAT_BODY(UartPage);
    (void)out.page.title.assign("UART Mode");
    out.title_arrow = OsdRenderer::kArrowNone;
    const app::UartPersist now = desk_.live();
    const proto::OsdRow last = last_osd_row(osd_height());

    proto::OsdRow at{};
    const auto line = [&](std::string_view text, ClassicMarks marks) {
        PageRow row;
        row.classic = classic_row(at, text, marks);
        (void)out.push(row);
        at = at + proto::kOneOsdRow;
    };
    const auto blank = [&] {
        line({}, {});
    };
    const auto item = [&](Item it) {
        if (!shown_(it))
            return;
        line(
            text_(it),
            {.inverted = it == sel_,
             .stippled = it == Item::Soundfont && now.midilink != MidiLinkMode::FSynth}
        );
    };

    blank();
    item(Item::Connection);
    blank();
    item(Item::Link);
    item(Item::MidiLink);
    item(Item::Synth);
    if (shown_(Item::Soundfont))
        blank();
    item(Item::Soundfont);
    if (shown_(Item::MidiLink))
        blank();
    item(Item::Baud);
    if (shown_(Item::Reset))
        blank();
    item(Item::Reset);
    item(Item::Save);
    while (at < last)
        blank();
    item(Item::Exit);
    return true;
}

Transition UartPage::handle(const UiEvent& ev) {
    TASTY_SEAT_BODY(UartPage);
    const OptionsKeys k = OptionsKeys::of(ev);
    if (k.menu || k.left)
        return Transition::pop();
    if (!(k.select || k.plus || k.minus) || !shown_(sel_))
        return Transition{};
    return act_(sel_, k.minus ? CycleDir::Back : CycleDir::Next, k.select);
}

Transition UartPage::act_(Item item, CycleDir dir, bool select) {
    const app::UartPersist now = desk_.live();
    switch (item) {
        case Item::Connection:
            return Transition::push(PageId::UartMode);
        case Item::Link:
            route_(stepped_modem_link(now.midilink, dir));
            return Transition{};
        case Item::MidiLink:
            route_(stepped_midi_route(now.midilink, dir, app::proc::usb_midi_present()));
            return Transition{};
        case Item::Synth:
            if (now.midilink == MidiLinkMode::UsbMidi)
                return Transition::push(PageId::Mt32Usb);
            route_(toggled_synth(now.midilink));
            return Transition{};
        case Item::Soundfont:
            if (!select || now.midilink != MidiLinkMode::FSynth)
                return Transition{};
            return open_soundfonts_();
        case Item::Baud:
            return select ? Transition::push(PageId::UartBaud) : Transition{};
        case Item::Reset:
            if (!select)
                return Transition{};
            desk_.restart();
            return Transition::pop();
        case Item::Save:
            return select ? save_() : Transition{};
        case Item::Exit:
        case Item::kCount:
            break;
    }
    return Transition::leave();
}

void UartPage::route_(MidiLinkMode to) {
    (void)desk_.enter({desk_.live().mode, to}, SerialDesk::Apply::Restart);
}

Transition UartPage::open_soundfonts_() {
    if (!browser_) {
        desk_.refuse();
        return Transition{};
    }
    BrowserSession::Request req;
    req.start_path = app::proc::midilink_soundfont();
    req.extensions = "SF2";
    req.scan.include_dirs = true;
    req.policy.text_defaults = true;
    req.host = infra::opt_ref_of(static_cast<IBrowserHost*>(this));
    return browser_->open(PageId::Browser, std::move(req));
}

Transition UartPage::on_picked(const BrowserEntry&, std::string_view path) {
    TASTY_SEAT_BODY(UartPage);
    if (!app::proc::mlinkutil_soundfont(path))
        desk_.refuse();
    return Transition::pop();
}

Transition UartPage::on_cancel() {
    TASTY_SEAT_BODY(UartPage);
    return Transition::pop();
}

Transition UartPage::save_() {
    const infra::OptRef<const app::UartView> view = desk_.view();
    const auto latched = [&view](app::BaudSpace space) {
        const SpeedList list{view->menu(space)};
        return list.at(list.place_of(view->binding.picks().in(space)));
    };
    const bool armed = view
        && writes_
        && arm_serial_save(*writes_,
                           view->core.view(),
                           view->binding.live(),
                           {latched(app::BaudSpace::Uart),
                            latched(app::BaudSpace::Midi),
                            latched(app::BaudSpace::Mlink)});
    if (!armed) {
        desk_.refuse();
        return Transition{};
    }
    if (mt32_)
        mt32_->save();
    return Transition::pop();
}

}
