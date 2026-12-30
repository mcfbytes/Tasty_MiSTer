// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/input/raw_key_edge.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"

namespace mister::infra::xthread {
class DiagLog;
}

namespace mister::app::input {

class MenuEdges {
    TASTY_SEAT_RESIDENT(Input);

public:
    MenuEdges(MenuKeyInbox& ring, xthread::DiagLog& diag) noexcept : ring_(ring), diag_(diag) {}

    MenuEdges(const MenuEdges&) = delete;
    MenuEdges& operator=(const MenuEdges&) = delete;

    [[nodiscard]] bool push_ui_edge(const RawKeyEdge& e);

    [[nodiscard]] bool push_joy_menu_edge(const RawKeyEdge& e);

    void park() noexcept { muted_ = true; }

    void unpark() noexcept { muted_ = false; }

    [[nodiscard]] infra::Tally pushed() const noexcept { return pushed_; }

    [[nodiscard]] infra::Tally dropped() const noexcept { return dropped_; }

    [[nodiscard]] infra::Tally joy_edges() const noexcept { return joy_edges_; }

private:
    MenuKeyInbox& ring_;
    xthread::DiagLog& diag_;
    bool muted_ = false;
    infra::Tally pushed_{};
    infra::Tally dropped_{};
    infra::Tally joy_edges_{};
};

}
