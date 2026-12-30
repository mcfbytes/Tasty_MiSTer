// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/hd/page_description.h"
#include "ui/hd_plan.h"

namespace mister::ui {

template <class State>
class IStateRow {
public:
    virtual ~IStateRow() = default;

    [[nodiscard]] virtual bool shown(const State&, const RowView&) const { return true; }

    [[nodiscard]] virtual std::optional<RowKey> key() const { return std::nullopt; }

    [[nodiscard]] virtual app::hd::PageDescription::Row describe(
        const State& s,
        const RowView& cx
    ) const = 0;
    virtual Transition select(State& s, const RowCx& cx) = 0;

    virtual Transition step(State&, CycleDir, const RowCx&) { return Transition{}; }

    [[nodiscard]] virtual std::optional<Transition> answer(State&, const PopupAnswer&, PageCall&) {
        return std::nullopt;
    }

protected:
    IStateRow() = default;
    IStateRow(const IStateRow&) = default;
    IStateRow& operator=(const IStateRow&) = default;
};

}
