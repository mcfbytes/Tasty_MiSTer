// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>

#include "app/hd/tier_set.h"
#include "infra/seat.h"
#include "ui/navigator.h"
#include "ui/transition.h"
#include "ui/types.h"
#include "ui/ui_event.h"
#include "infra/tally.h"

namespace mister::ui {

class OsdStylePreference;
class Page;
struct PageView;

class HdKeyRemap final {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Refresh {
        UiEvent ev;
        bool one_page = false;
    };

    struct Settled {
        Transition t;
        bool dropped = false;
    };

    struct Axis {
        enum class Move : std::uint8_t { None, Strip, Tier };
        Move move = Move::None;
        Navigator::Direction d = Navigator::Direction::Up;
        MenuMask run{};
    };

    [[nodiscard]] Axis axis(
        const Page& top,
        const OsdStylePreference& style,
        UiButtonMask buttons,
        const PageView& at
    );
    [[nodiscard]] Axis axis_of(
        const Page& top,
        app::hd::TierSet across,
        UiButtonMask buttons,
        const PageView& at
    );

    bool apply(const Axis& a, Navigator& nav) noexcept;

    void pin_across(app::hd::TierSet across) noexcept { pinned_across_ = across; }

    [[nodiscard]] Refresh refresh(const Page& top, const UiEvent& ev, const PageView& at);
    [[nodiscard]] static Settled settle(const Transition& answer, std::size_t depth) noexcept;

    infra::Tally steps_rewritten() const noexcept { return steps_; }

    infra::Tally backs_rewritten() const noexcept { return backs_; }

    infra::Tally axis_moves() const noexcept { return axes_; }

private:
    [[nodiscard]] bool selected_row_steps(const Page& top, const PageView& at) const;

    infra::Tally steps_{};
    infra::Tally backs_{};
    infra::Tally axes_{};
    std::optional<app::hd::TierSet> pinned_across_;
};

}
