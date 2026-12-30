// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <optional>
#include <string_view>
#include <utility>
#include <vector>

#include "app/hd/page_description.h"
#include "app/status_demand.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "ui/connect_demand.h"
#include "ui/footnote.h"
#include "ui/hd_plan.h"
#include "ui/page_id.h"
#include "ui/row.h"
#include "ui/slot_id.h"
#include "ui/slot_range.h"
#include "ui/status_panes/pane_unit.h"
#include "ui/status_panes/status_pane_parts.h"
#include "ui/transition.h"
#include "ui/types.h"

namespace mister::ui {

struct HdPlanInputs;

template <class Item>
class StatusPaneOf : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

    struct Entry {
        Item item;
        PaneUnit unit{};
    };

public:
    StatusPaneOf(const StatusPaneOf&) = delete;
    StatusPaneOf& operator=(const StatusPaneOf&) = delete;

    PageId id() const final {
        TASTY_SEAT_BODY(StatusPaneOf);
        return PageId::HdStatusPane;
    }

    std::string_view title() const final {
        TASTY_SEAT_BODY(StatusPaneOf);
        return parts_.brief().title;
    }

    [[nodiscard]] RowCount row_count() const final {
        TASTY_SEAT_BODY(StatusPaneOf);
        return RowCount::truncating(entries_.size());
    }

    [[nodiscard]] app::StatusDemand status_demand() const final {
        TASTY_SEAT_BODY(StatusPaneOf);
        return parts_.brief().status;
    }

    [[nodiscard]] ConnectDemand connect_demand() const final {
        TASTY_SEAT_BODY(StatusPaneOf);
        return parts_.brief().connect;
    }

    [[nodiscard]] bool row_shown(RowIndex i, const PageView& at) const final {
        TASTY_SEAT_BODY(StatusPaneOf);
        const infra::OptRef<const Entry> entry = entry_at_(SlotId::at(i));
        return entry && do_shown(parts_, entry->item, entry->unit, at);
    }

    [[nodiscard]] app::hd::PageDescription::Row row_describe(
        RowIndex i,
        const PageView& at
    ) const final {
        TASTY_SEAT_BODY(StatusPaneOf);
        const infra::OptRef<const Entry> entry = entry_at_(SlotId::at(i));
        if (!entry)
            return app::hd::PageDescription::Row{};
        return parts_.describe(do_line(parts_, entry->item, entry->unit, at), i, at);
    }

    Transition row_select(RowIndex i, PageCall& at) final {
        TASTY_SEAT_BODY(StatusPaneOf);
        const infra::OptRef<const Entry> entry = entry_at_(SlotId::at(i));
        if (entry)
            parts_.toggle_reveal(do_line(parts_, entry->item, entry->unit, at.view()), i, at);
        return Transition{};
    }

    [[nodiscard]] Footnote row_footnote(RowIndex i, const PageView& at) const final {
        TASTY_SEAT_BODY(StatusPaneOf);
        const infra::OptRef<const Entry> entry = entry_at_(SlotId::at(i));
        if (!entry)
            return Footnote{};
        return parts_.footnote(do_line(parts_, entry->item, entry->unit, at), i, at);
    }

protected:
    using Line = StatusPaneParts::Line;
    using Brief = StatusPaneParts::Brief;

    class Layout {
    public:
        void add(Item item, PaneUnit unit = PaneUnit{0}) {
            entries_.push_back(Entry{.item = item, .unit = unit});
        }

        [[nodiscard]] std::vector<Entry> take() && noexcept { return std::move(entries_); }

    private:
        std::vector<Entry> entries_{};
    };

    StatusPaneOf(const HdPlanInputs& in, Brief brief, Layout layout)
        : parts_(in, brief),
          entries_(std::move(layout).take()),
          all_(SlotRange::table(RowCount::truncating(entries_.size()))) {
        TASTY_SEAT_BODY(StatusPaneOf);
    }

private:
    [[nodiscard]] virtual bool do_shown(
        const StatusPaneParts& parts,
        Item item,
        PaneUnit unit,
        const PageView& at
    ) const = 0;

    [[nodiscard]] virtual Line do_line(
        const StatusPaneParts& parts,
        Item item,
        PaneUnit unit,
        const PageView& at
    ) const = 0;

    [[nodiscard]] infra::OptRef<const Entry> entry_at_(SlotId slot) const {
        const std::optional<std::size_t> at = all_.subscript_of(slot);
        if (!at)
            return {};
        return infra::OptRef<const Entry>{entries_[*at]};
    }

    StatusPaneParts parts_;
    std::vector<Entry> entries_;
    SlotRange all_;
};

}
