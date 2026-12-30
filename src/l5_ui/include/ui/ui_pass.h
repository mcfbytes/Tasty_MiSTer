// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "infra/message_sum.h"

namespace mister::ui {

struct UiPassStep {
    enum class Step : std::uint8_t {
        Notices,
        Buttons,
        MenuKeyHold,
        BootHold,
        InfoNotice,
        Board,
        Controllers,
        HdVerdict,
        Wake,
        Settings,
        Pump,
        FrontEnd,
        IniName,
        IdleClock,
        Autosave,
        Loads,
        HdScreen,
        HdSettle,
        Edge,
        kCount,
    };

    struct Order {
        Step first;
        Step then;
        std::string_view why;
    };

    Step step;
    std::string_view reason;
};

inline constexpr std::array kUiPassSteps{
    UiPassStep{
        UiPassStep::Step::Notices,
        "the popups T-UI's coworkers raised this pass, T-NIC's refused pick among them, are "
        "presented first: each is up before the round's buttons and Rescue, and a presented "
        "one pumps this round"
    },
    UiPassStep{
        UiPassStep::Step::Buttons,
        "the board buttons on every round, before the predicate: a key they synthesize "
        "pumps this round, and the core edge they settle restarts the Menu key's hold"
    },
    UiPassStep{
        UiPassStep::Step::MenuKeyHold,
        "the Menu key's hold is acted on the round it falls due, before the pump: "
        "Rescue's page and its safe picture come before anything is drawn"
    },
    UiPassStep{
        UiPassStep::Step::BootHold,
        "the boot hold opens Rescue in place of the root the load opened, before the HD "
        "verdict could serve that load's owed open and before the HD screen hears of the "
        "root"
    },
    UiPassStep{
        UiPassStep::Step::InfoNotice,
        "the core's messages are taken once a round, before the predicate: a posted one "
        "pumps this round"
    },
    UiPassStep{
        UiPassStep::Step::Board,
        "the indicator board and its classic page before the predicate: a posted toast or "
        "an expiry pumps this round"
    },
    UiPassStep{
        UiPassStep::Step::Controllers,
        "the Controllers port is pumped once a round whether or not the OSD is open: it is "
        "the only reader of the roster and frame cells, and a move's repaint feeds the "
        "predicate"
    },
    UiPassStep{
        UiPassStep::Step::HdVerdict,
        "the HD verdict from the status the last tick sampled, before the pump: an open "
        "the pump decodes reads this round's verdict, never the default"
    },
    UiPassStep{
        UiPassStep::Step::Wake,
        "the wake predicate after every step that can raise work: the facts a pump draws "
        "from are compared first, so a changed one repaints this round, and the info "
        "window's origin and plane are stamped on every round"
    },
    UiPassStep{
        UiPassStep::Step::Settings,
        "the settings port takes its cells on a pumped round, before the model pumps, and a "
        "moved INI parse reaches its follower first: the pages draw this round's values"
    },
    UiPassStep{
        UiPassStep::Step::Pump,
        "the host is sampled once per pump and never on an idle round, then the model "
        "pumps: the sample comes first so a page draws this round's facts"
    },
    UiPassStep{
        UiPassStep::Step::FrontEnd,
        "the front end's background mode and F1's ack window after the cells synced, on "
        "the stack the pump left: a hosted launcher or the console view owns the screen"
    },
    UiPassStep{
        UiPassStep::Step::IniName,
        "the active INI's name follows MAIN's catalog, recomputed on a new generation "
        "only, before the HD screen takes it"
    },
    UiPassStep{
        UiPassStep::Step::IdleClock,
        "the idle level and its one sleep or wake order after the pump, from the page the "
        "pump left on top; its instant is the one the later steps share"
    },
    UiPassStep{
        UiPassStep::Step::Autosave,
        "the menu's focus and the auto-save clock after the pump and after the board's "
        "step: a post made now opens its page on the next round"
    },
    UiPassStep{
        UiPassStep::Step::Loads,
        "the load in flight is sampled before the HD screen's tick: warm is the screen as "
        "the round began"
    },
    UiPassStep{
        UiPassStep::Step::HdScreen,
        "a bound screen is ticked on every round, idle ones included, after the pump: the "
        "page, the header and the Loading view are this round's"
    },
    UiPassStep{
        UiPassStep::Step::HdSettle,
        "the verdict again after the tick, which settles an owed open, then the fault "
        "watch over the model's copy"
    },
    UiPassStep{
        UiPassStep::Step::Edge,
        "the round's target and present bit last: read after the screen's tick and after "
        "every step that can clear or reopen the stack"
    },
};

inline constexpr std::array kUiPassOrder{
    UiPassStep::Order{
        UiPassStep::Step::Notices,
        UiPassStep::Step::Buttons,
        "a popup raised before the round is up before a button can clear the stack"
    },
    UiPassStep::Order{
        UiPassStep::Step::Notices,
        UiPassStep::Step::Wake,
        "a presented popup is work this round"
    },
    UiPassStep::Order{
        UiPassStep::Step::Buttons,
        UiPassStep::Step::MenuKeyHold,
        "a core edge restarts the Menu key's running hold before it is judged"
    },
    UiPassStep::Order{
        UiPassStep::Step::Buttons,
        UiPassStep::Step::BootHold,
        "the boot hold is latched at the core edge and spent the same round"
    },
    UiPassStep::Order{
        UiPassStep::Step::Buttons,
        UiPassStep::Step::Wake,
        "a key the buttons synthesize, or an act, is work this round"
    },
    UiPassStep::Order{
        UiPassStep::Step::MenuKeyHold,
        UiPassStep::Step::Wake,
        "a hold that fired is work this round"
    },
    UiPassStep::Order{
        UiPassStep::Step::BootHold,
        UiPassStep::Step::Wake,
        "the boot hold's Rescue is work this round"
    },
    UiPassStep::Order{
        UiPassStep::Step::InfoNotice,
        UiPassStep::Step::Wake,
        "a posted message is work this round"
    },
    UiPassStep::Order{
        UiPassStep::Step::Board,
        UiPassStep::Step::Wake,
        "a posted toast or an expiry is work this round"
    },
    UiPassStep::Order{
        UiPassStep::Step::Controllers,
        UiPassStep::Step::Wake,
        "a moved roster's repaint feeds the predicate"
    },
    UiPassStep::Order{
        UiPassStep::Step::BootHold,
        UiPassStep::Step::HdVerdict,
        "Rescue takes the owed HD open's place: the verdict must not open a root "
        "the hold discards"
    },
    UiPassStep::Order{
        UiPassStep::Step::BootHold,
        UiPassStep::Step::HdScreen,
        "the HD screen is never told of the root the load opened"
    },
    UiPassStep::Order{
        UiPassStep::Step::HdVerdict,
        UiPassStep::Step::Pump,
        "an open the pump decodes reads this round's verdict"
    },
    UiPassStep::Order{
        UiPassStep::Step::Wake,
        UiPassStep::Step::Pump,
        "the pump runs on the predicate's answer and stamps the facts it compared"
    },
    UiPassStep::Order{
        UiPassStep::Step::Wake,
        UiPassStep::Step::Settings,
        "an idle round takes no cell and sends no edit"
    },
    UiPassStep::Order{
        UiPassStep::Step::Settings,
        UiPassStep::Step::Pump,
        "the model's flush and its pages follow the port's cells of this round"
    },
    UiPassStep::Order{
        UiPassStep::Step::Wake,
        UiPassStep::Step::IdleClock,
        "the idle clock reads the knobs the predicate sampled"
    },
    UiPassStep::Order{
        UiPassStep::Step::Wake,
        UiPassStep::Step::Edge,
        "the edge says whether the round pumped"
    },
    UiPassStep::Order{
        UiPassStep::Step::Pump,
        UiPassStep::Step::FrontEnd,
        "the front end reads the cells the pump synced and the stack it left"
    },
    UiPassStep::Order{
        UiPassStep::Step::Pump,
        UiPassStep::Step::IdleClock,
        "the idle level reads the page the pump left on top"
    },
    UiPassStep::Order{
        UiPassStep::Step::Pump,
        UiPassStep::Step::Autosave,
        "the focus it publishes is the one the pump left"
    },
    UiPassStep::Order{
        UiPassStep::Step::Board,
        UiPassStep::Step::Autosave,
        "a post made this round opens its page on the next"
    },
    UiPassStep::Order{
        UiPassStep::Step::Pump,
        UiPassStep::Step::HdScreen,
        "the page described is the one the pump left"
    },
    UiPassStep::Order{
        UiPassStep::Step::FrontEnd,
        UiPassStep::Step::HdScreen,
        "the screen's tick takes this round's background"
    },
    UiPassStep::Order{
        UiPassStep::Step::IniName,
        UiPassStep::Step::HdScreen,
        "the screen's tick takes this round's INI name and profile slot"
    },
    UiPassStep::Order{
        UiPassStep::Step::IdleClock,
        UiPassStep::Step::HdScreen,
        "the screen's tick takes this round's idle level"
    },
    UiPassStep::Order{
        UiPassStep::Step::FrontEnd,
        UiPassStep::Step::Edge,
        "the target reads whether the console view owned the keys after the pump"
    },
    UiPassStep::Order{
        UiPassStep::Step::IdleClock,
        UiPassStep::Step::Autosave,
        "the auto-save clock takes the idle clock's instant"
    },
    UiPassStep::Order{
        UiPassStep::Step::IdleClock,
        UiPassStep::Step::Loads,
        "the load watch takes the idle clock's instant"
    },
    UiPassStep::Order{
        UiPassStep::Step::IdleClock,
        UiPassStep::Step::HdSettle,
        "the fault watch takes the idle clock's instant"
    },
    UiPassStep::Order{
        UiPassStep::Step::Loads,
        UiPassStep::Step::HdScreen,
        "warm is the screen before this round's tick, and the Loading view "
        "described is this round's"
    },
    UiPassStep::Order{
        UiPassStep::Step::HdScreen,
        UiPassStep::Step::HdSettle,
        "the verdict after the tick settles an owed open"
    },
    UiPassStep::Order{
        UiPassStep::Step::HdScreen,
        UiPassStep::Step::Edge,
        "the target reads the screen's intent after the tick an open lands in"
    },
    UiPassStep::Order{
        UiPassStep::Step::HdSettle,
        UiPassStep::Step::Edge,
        "the target and the present bit read the stack after a settled open or a "
        "fatal clear"
    },
};

consteval bool ui_pass_order_holds(const std::array<UiPassStep, kUiPassSteps.size()>& pass) {
    if (pass.size() != infra::ordinal(UiPassStep::Step::kCount))
        return false;
    for (std::size_t i = 0; i < pass.size(); ++i) {
        if (infra::ordinal(pass[i].step) != i || pass[i].reason.empty())
            return false;
    }
    for (const UiPassStep::Order& o : kUiPassOrder) {
        if (o.why.empty() || infra::ordinal(o.first) >= infra::ordinal(o.then))
            return false;
    }
    return true;
}

static_assert(ui_pass_order_holds(kUiPassSteps));

}
