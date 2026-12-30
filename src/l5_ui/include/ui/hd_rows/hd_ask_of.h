// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <utility>

#include "infra/seat.h"
#include "ui/hd_rows/hd_action.h"
#include "ui/hd_rows/hd_ask_row.h"
#include "ui/hd_rows/state_row.h"

namespace mister::ui {

template <class State, class Action>
class HdAskOf final : public IStateRow<State> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdAskOf(const HdAskRow::Spec& spec, Action action = Action{}) noexcept
        : face_(spec),
          action_(std::move(action)) {}

    bool shown(const State&, const RowView& cx) const override {
        TASTY_SEAT_BODY(HdAskOf);
        return face_.shown(cx);
    }

    std::optional<RowKey> key() const override {
        TASTY_SEAT_BODY(HdAskOf);
        return face_.key();
    }

    app::hd::PageDescription::Row describe(const State&, const RowView& cx) const override {
        TASTY_SEAT_BODY(HdAskOf);
        return face_.describe(cx);
    }

    Transition select(State&, const RowCx& cx) override {
        TASTY_SEAT_BODY(HdAskOf);
        return face_.select(cx);
    }

    std::optional<Transition> answer(State& s, const PopupAnswer& a, PageCall& at) override {
        TASTY_SEAT_BODY(HdAskOf);
        const std::optional<bool> said = face_.said(a);
        if (!said)
            return std::nullopt;
        return *said ? action_.on_yes(s, at) : Transition::pop();
    }

private:
    HdAskRow face_;
    Action action_;
};

}
