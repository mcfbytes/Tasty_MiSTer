// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/hd/icon_id.h"
#include "app/hd/page_description.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "ui/first_boot_notice.h"
#include "ui/hd_plan.h"
#include "ui/hd_rows/state_row.h"
#include "ui/types.h"

namespace mister::ui {

struct HdRowPlanTestAccess;

template <class State>
class HdRowList {
    TASTY_SEAT_RESIDENT(Ui);

public:
    using Label = decltype(app::hd::PageDescription::Row::label);

    struct Entry {
        std::unique_ptr<IRow> free{};
        std::unique_ptr<IStateRow<State>> bound{};
        std::string help{};
        std::optional<typename State::Gate> gate{};
        app::hd::IconId icon = app::hd::IconId::None;
        std::optional<Label> label{};
        std::optional<RowKey> key{};
        bool notice = false;
    };

    Entry& add(std::unique_ptr<IRow> row) {
        TASTY_SEAT_BODY(HdRowList);
        return entries_.emplace_back(Entry{.free = std::move(row)});
    }

    Entry& add(std::unique_ptr<IStateRow<State>> row) {
        TASTY_SEAT_BODY(HdRowList);
        return entries_.emplace_back(Entry{.bound = std::move(row)});
    }

    void insert(RowIndex at, std::unique_ptr<IRow> row) {
        insert_(at, Entry{.free = std::move(row)});
    }

    void insert(RowIndex at, std::unique_ptr<IStateRow<State>> row) {
        insert_(at, Entry{.bound = std::move(row)});
    }

    void clear() noexcept { entries_.clear(); }

    [[nodiscard]] RowCount size() const noexcept { return RowCount::truncating(entries_.size()); }

    [[nodiscard]] std::string_view help(RowIndex i) const noexcept {
        const infra::OptRef<const Entry> e = entry_(i);
        return e ? std::string_view{e->help} : std::string_view{};
    }

    [[nodiscard]] bool shown(RowIndex i, const State& s, const RowView& cx) const {
        const infra::OptRef<const Entry> e = entry_(i);
        if (!e || (e->gate && !s.open(*e->gate)))
            return false;
        return e->free ? e->free->shown(cx) : e->bound->shown(s, cx);
    }

    [[nodiscard]] std::optional<RowKey> key(RowIndex i) const {
        const infra::OptRef<const Entry> e = entry_(i);
        if (!e)
            return std::nullopt;
        if (e->key)
            return e->key;
        return e->free ? e->free->key() : e->bound->key();
    }

    [[nodiscard]] app::hd::PageDescription::Row describe(
        RowIndex i,
        const State& s,
        const RowView& cx
    ) const {
        const infra::OptRef<const Entry> e = entry_(i);
        if (!e)
            return app::hd::PageDescription::Row{};
        app::hd::PageDescription::Row r = e->free ? e->free->describe(cx)
                                                  : e->bound->describe(s, cx);
        if (e->label)
            r.label = *e->label;
        if (r.icon == app::hd::IconId::None)
            r.icon = e->icon;
        return r;
    }

    Transition select(RowIndex i, State& s, const RowCx& cx) {
        TASTY_SEAT_BODY(HdRowList);
        const infra::OptRef<const Entry> e = entry_(i);
        if (!e)
            return Transition{};
        if (e->notice)
            FirstBootNotice::dismiss_in(cx.at.ctx);
        return e->free ? e->free->select(cx) : e->bound->select(s, cx);
    }

    Transition step(RowIndex i, CycleDir dir, State& s, const RowCx& cx) {
        TASTY_SEAT_BODY(HdRowList);
        const infra::OptRef<const Entry> e = entry_(i);
        if (!e)
            return Transition{};
        if (e->notice)
            FirstBootNotice::dismiss_in(cx.at.ctx);
        return e->free ? e->free->step(dir, cx) : e->bound->step(s, dir, cx);
    }

    [[nodiscard]] std::optional<Transition> answer(State& s, const PopupAnswer& a, PageCall& at) {
        for (const Entry& e : entries_) {
            const std::optional<Transition> said = e.free ? e.free->answer(a, at)
                                                          : e.bound->answer(s, a, at);
            if (said)
                return said;
        }
        return std::nullopt;
    }

private:
    friend struct HdRowPlanTestAccess;

    void insert_(RowIndex at, Entry entry) {
        entries_.insert(entries_.begin() + (at - RowIndex{}).as_int(), std::move(entry));
    }

    [[nodiscard]] infra::OptRef<const Entry> entry_(RowIndex i) const noexcept {
        return RowSpan<const Entry>{entries_}.find(i);
    }

    std::vector<Entry> entries_{};
};

}
