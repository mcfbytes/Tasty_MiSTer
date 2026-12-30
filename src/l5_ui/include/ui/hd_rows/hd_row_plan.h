// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <type_traits>
#include <utility>

#include "app/hd/page_description.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "ui/hd_plan.h"
#include "ui/hd_rows/hd_row_list.h"
#include "ui/options_surface.h"
#include "ui/settings/setting_host.h"

namespace mister::ui {

struct HdRowPlanTestAccess;

template <class State>
class HdRowPlan : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    [[nodiscard]] RowCount row_count() const final {
        TASTY_SEAT_BODY(HdRowPlan);
        return list_.size();
    }

    [[nodiscard]] bool row_shown(RowIndex i, const PageView& at) const final {
        TASTY_SEAT_BODY(HdRowPlan);
        return list_.shown(i, state_, view_of_(at));
    }

    [[nodiscard]] std::optional<RowKey> row_key(RowIndex i) const final {
        TASTY_SEAT_BODY(HdRowPlan);
        return list_.key(i);
    }

    [[nodiscard]] app::hd::PageDescription::Row row_describe(
        RowIndex i,
        const PageView& at
    ) const final {
        TASTY_SEAT_BODY(HdRowPlan);
        return list_.describe(i, state_, view_of_(at));
    }

    Transition row_select(RowIndex i, PageCall& at) final {
        TASTY_SEAT_BODY(HdRowPlan);
        const Transition t = act_(at, [&](const RowCx& cx) { return list_.select(i, state_, cx); });
        after_row(at);
        return t;
    }

    Transition row_step(RowIndex i, CycleDir dir, PageCall& at) final {
        TASTY_SEAT_BODY(HdRowPlan);
        const Transition t = act_(at, [&](const RowCx& cx) {
            return list_.step(i, dir, state_, cx);
        });
        after_row(at);
        return t;
    }

    [[nodiscard]] std::optional<Transition> row_answer(
        const PopupAnswer& answer,
        PageCall& at
    ) final {
        TASTY_SEAT_BODY(HdRowPlan);
        const std::optional<Transition> said = list_.answer(state_, answer, at);
        after_row(at);
        return said;
    }

    [[nodiscard]] Footnote row_footnote(RowIndex i, const PageView&) const override {
        TASTY_SEAT_BODY(HdRowPlan);
        Footnote note{};
        (void)note.help.assign(list_.help(i));
        return note;
    }

protected:
    template <class... Args>
    explicit HdRowPlan(Args&&... args) : state_(std::forward<Args>(args)...) {}

    HdRowPlan(const HdRowPlan&) = delete;
    HdRowPlan& operator=(const HdRowPlan&) = delete;

    virtual void after_row(PageCall&) {}

    State state_;
    HdRowList<State> list_{};

private:
    friend struct HdRowPlanTestAccess;

    [[nodiscard]] RowView view_of_(const PageView& lent) const {
        RowView cx{.at = lent};
        if constexpr (requires(const State& s) { s.desk(); })
            cx.at.desk = infra::OptRef<const IOptionsSurface>{state_.desk()};
        if constexpr (std::is_base_of_v<ISettingHost, State>)
            cx.settings = infra::OptRef<const ISettingHost>{state_};
        if (cx.at.desk)
            cx.host = infra::OptRef<const IOptionHost>{*cx.at.desk};
        return cx;
    }

    template <class Verb>
    auto with_hosts_(PageCall& call, Verb&& verb) {
        RowCx cx{.at = call};
        if constexpr (std::is_base_of_v<ISettingHost, State>)
            cx.settings = infra::OptRef<ISettingHost>{state_};
        if constexpr (requires { typename State::RowHost; }) {
            if (call.options) {
                typename State::RowHost host{call.options->desk};
                cx.host = infra::OptRef<IOptionHost>{host};
                return verb(cx);
            }
        } else {
            if (call.options)
                cx.host = infra::OptRef<IOptionHost>{call.options->desk};
        }
        return verb(cx);
    }

    template <class Verb>
    auto act_(PageCall& at, Verb&& verb) {
        if constexpr (requires(State& s) { s.desk(); }) {
            OptionsLend own{state_.desk()};
            PageCall call = at;
            call.options = infra::OptRef<OptionsLend>{own};
            return with_hosts_(call, std::forward<Verb>(verb));
        } else {
            return with_hosts_(at, std::forward<Verb>(verb));
        }
    }
};

}
