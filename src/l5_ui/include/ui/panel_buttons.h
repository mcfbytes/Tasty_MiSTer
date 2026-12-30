// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "app/types.h"
#include "infra/enum_set.h"
#include "infra/message_sum.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "proto/link_event.h"

namespace mister::ui {

class PanelButtons {
    TASTY_SEAT_RESIDENT(Ui);

public:
    using Time = os::RawMonotonicClock::time_point;

    enum class Act : std::uint8_t {
        CoreEdgeReset,
        BootHold,
        OsdLongPress,
        OsdRescueHold,
        OsdTap,
        UserLongPress,
        UserHoldEnd,
        UserTap,
        UserRelease,
        kCount,
    };
    using Acts = infra::EnumSet<Act>;

    static constexpr std::array<Act, infra::ordinal(Act::kCount)> kActOrder{
        Act::CoreEdgeReset,
        Act::BootHold,
        Act::OsdLongPress,
        Act::OsdRescueHold,
        Act::OsdTap,
        Act::UserLongPress,
        Act::UserHoldEnd,
        Act::UserTap,
        Act::UserRelease,
    };

    static constexpr std::chrono::milliseconds kOsdLongPress{3000};
    static constexpr std::chrono::milliseconds kUserLongPress{1500};

    static constexpr std::chrono::milliseconds kCorePopLead{1000};

    void on_level(const proto::LinkEvent::ButtonLevel& level, const os::IClock& clock) noexcept;

    [[nodiscard]] Acts on_core_edge(
        app::CoreEdgeSeq edges,
        bool front_end,
        const os::IClock& clock
    ) noexcept;

    [[nodiscard]] Acts sample_osd(
        Time now,
        std::chrono::milliseconds rescue_hold,
        bool playlist
    ) noexcept;

    [[nodiscard]] Acts sample_user(Time now, bool menu_has_focus) noexcept;

    infra::Tally button_edges() const noexcept { return button_edges_; }

    infra::Tally button_longpresses() const noexcept { return button_longs_; }

    infra::Tally button_levels() const noexcept { return button_levels_; }

    std::chrono::milliseconds last_hold() const noexcept { return last_hold_; }

    infra::Tally button_core_resets() const noexcept { return button_core_resets_; }

    infra::Tally button_actions() const noexcept { return button_actions_; }

private:
    struct ButtonMachine {
        TASTY_SEAT_EXEMPT(component);

        bool press_edge(
            bool level,
            os::RawMonotonicClock::time_point now,
            std::chrono::milliseconds hold
        ) noexcept {
            if (!level || last_)
                return false;
            long_at_ = now + hold;
            pressed_at_ = now;
            return true;
        }

        bool long_ready(bool level, os::RawMonotonicClock::time_point now) noexcept {
            if (!level || consumed_ || now < long_at_)
                return false;
            consumed_ = true;
            return true;
        }

        bool rescue_ready(
            bool level,
            os::RawMonotonicClock::time_point now,
            std::chrono::milliseconds hold
        ) noexcept {
            if (!level || rescued_ || adopted_ || now - pressed_at_ < hold)
                return false;
            rescued_ = true;
            consumed_ = true;
            return true;
        }

        [[nodiscard]] std::optional<std::chrono::nanoseconds> release_hold(
            bool level,
            os::RawMonotonicClock::time_point now
        ) const noexcept {
            if (level || !last_)
                return std::nullopt;
            return now - pressed_at_;
        }

        [[nodiscard]] bool consumed() const noexcept { return consumed_; }

        void sit_out(os::RawMonotonicClock::time_point now) noexcept {
            pressed_at_ = now;
            last_ = true;
            consumed_ = true;
            rescued_ = true;
        }

        void wait_out(os::RawMonotonicClock::time_point now) noexcept {
            pressed_at_ = now;
            rescued_ = rescued_ || adopted_;
            waited_ = true;
            last_ = true;
            consumed_ = true;
            adopted_ = false;
        }

        void adopt_press(
            os::RawMonotonicClock::time_point now,
            std::chrono::milliseconds hold
        ) noexcept {
            last_ = true;
            pressed_at_ = now;
            long_at_ = now + hold;
            adopted_ = true;
        }

        [[nodiscard]] bool adopted() const noexcept { return adopted_; }

        [[nodiscard]] bool held() const noexcept { return last_; }

        [[nodiscard]] bool waited() const noexcept { return waited_; }

        void end_sample(bool level) noexcept {
            if (!level) {
                consumed_ = false;
                adopted_ = false;
                rescued_ = false;
                waited_ = false;
            }
            last_ = level;
        }

    private:
        bool last_ = false;
        bool consumed_ = false;
        bool adopted_ = false;
        bool rescued_ = false;
        bool waited_ = false;
        os::RawMonotonicClock::time_point long_at_{};

        os::RawMonotonicClock::time_point pressed_at_{};
    };

    ButtonMachine osd_btn_{};
    ButtonMachine user_btn_{};
    app::CoreEdgeSeq core_edges_seen_{};
    infra::Tally button_core_resets_{};
    infra::Tally button_edges_{};
    infra::Tally button_longs_{};
    infra::Tally button_levels_{};
    std::chrono::milliseconds last_hold_{0};

    infra::Tally button_actions_{};
    bool user_release_pending_ = false;
    bool osd_held_ = false;
    os::RawMonotonicClock::time_point osd_rose_at_{};
    bool user_held_ = false;

    bool boot_core_seen_ = false;
};

consteval bool panel_act_order_is_declared_order() {
    if (PanelButtons::kActOrder.size() != infra::ordinal(PanelButtons::Act::kCount))
        return false;
    for (std::size_t i = 0; i < PanelButtons::kActOrder.size(); ++i) {
        if (infra::ordinal(PanelButtons::kActOrder[i]) != i)
            return false;
    }
    return true;
}

static_assert(panel_act_order_is_declared_order());

}
