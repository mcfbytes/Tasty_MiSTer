// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/panel_buttons.h"

#include <chrono>
#include <optional>

namespace mister::ui {

void PanelButtons::on_level(
    const proto::LinkEvent::ButtonLevel& level,
    const os::IClock& clock
) noexcept {
    TASTY_SEAT_BODY(PanelButtons);
    button_levels_.add();
    if (level.osd && !osd_held_)
        osd_rose_at_ = clock.now();
    osd_held_ = level.osd;

    if (user_held_ && !level.user)
        user_release_pending_ = true;
    user_held_ = level.user;
}

PanelButtons::Acts PanelButtons::on_core_edge(
    app::CoreEdgeSeq edges,
    bool front_end,
    const os::IClock& clock
) noexcept {
    TASTY_SEAT_BODY(PanelButtons);
    Acts acts{};
    if (edges != core_edges_seen_) {
        core_edges_seen_ = edges;

        const bool held_at_boot = osd_held_;

        const Time at_edge = clock.now();
        const bool core_pop = osd_held_ && !front_end && at_edge - osd_rose_at_ <= kCorePopLead;
        osd_btn_ = ButtonMachine{};
        user_btn_ = ButtonMachine{};
        if (core_pop) {
            osd_btn_.adopt_press(osd_rose_at_, kOsdLongPress);
        } else if (osd_held_) {
            osd_btn_.sit_out(at_edge);
        }
        user_held_ = false;
        user_release_pending_ = false;
        acts.insert(Act::CoreEdgeReset);
        button_core_resets_.add();
        if (!boot_core_seen_ && front_end) {
            boot_core_seen_ = true;
            if (held_at_boot)
                acts.insert(Act::BootHold);
        }
    }
    return acts;
}

PanelButtons::Acts PanelButtons::sample_osd(
    Time now,
    std::chrono::milliseconds rescue_hold,
    bool playlist
) noexcept {
    TASTY_SEAT_BODY(PanelButtons);
    Acts acts{};
    const bool but = osd_held_;
    ButtonMachine& m = osd_btn_;

    if (playlist && but && (!m.held() || m.waited() || m.adopted()))
        m.wait_out(now);
    if (m.press_edge(but, now, kOsdLongPress))
        button_edges_.add();
    if (m.long_ready(but, now) && !m.adopted()) {
        button_longs_.add();
        button_actions_.add();
        acts.insert(Act::OsdLongPress);
    }

    if (m.rescue_ready(but, now, rescue_hold)) {
        button_actions_.add();
        acts.insert(Act::OsdRescueHold);
    }
    const std::optional<std::chrono::nanoseconds> held = m.release_hold(but, now);

    if (held)
        last_hold_ = std::chrono::duration_cast<std::chrono::milliseconds>(*held);

    if (held && !m.consumed()) {
        button_actions_.add();
        acts.insert(Act::OsdTap);
    }
    m.end_sample(but);
    return acts;
}

PanelButtons::Acts PanelButtons::sample_user(Time now, bool menu_has_focus) noexcept {
    TASTY_SEAT_BODY(PanelButtons);
    Acts acts{};
    const bool but = user_held_;
    ButtonMachine& m = user_btn_;
    if (menu_has_focus) {
        if (m.press_edge(but, now, kUserLongPress))
            button_edges_.add();
        if (m.long_ready(but, now)) {
            button_longs_.add();
            button_actions_.add();
            acts.insert(Act::UserLongPress);
        }
        const std::optional<std::chrono::nanoseconds> released = m.release_hold(but, now);
        if (released && !m.consumed()) {
            button_edges_.add();
            button_actions_.add();
            acts.insert(Act::UserTap);
        }
        if (released && m.consumed())
            acts.insert(Act::UserHoldEnd);
    } else if (user_release_pending_ || m.release_hold(but, now)) {

        acts.insert(Act::UserRelease);
    }
    user_release_pending_ = false;
    m.end_sample(but);
    return acts;
}

}
