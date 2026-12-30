// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "app/hd/page_description.h"
#include "app/host_vitals.h"
#include "infra/opt_ref.h"
#include "infra/tally.h"
#include "ui/ask_id.h"
#include "ui/connect_demand.h"
#include "ui/footnote.h"
#include "ui/page_call.h"
#include "ui/page_facts.h"
#include "ui/types.h"
#include "ui/row.h"
#include "ui/transition.h"
#include "ui/page_id.h"
#include "svc/types.h"

namespace mister::ui {

class IHdRewalk;
struct PopupAnswer;
struct SystemFacts;
struct SessionFacts;

class IHdPlan {
public:
    virtual ~IHdPlan() = default;

    [[nodiscard]] virtual PageId id() const = 0;

    [[nodiscard]] virtual PageFacts facts() const { return kDefaultPageFacts; }

    [[nodiscard]] virtual std::string_view title() const = 0;

    [[nodiscard]] virtual RowCount row_count() const = 0;
    [[nodiscard]] virtual bool row_shown(RowIndex i, const PageView& at) const = 0;

    [[nodiscard]] virtual std::optional<RowKey> row_key(RowIndex) const { return std::nullopt; }

    [[nodiscard]] virtual app::hd::PageDescription::Row row_describe(
        RowIndex i,
        const PageView& at
    ) const = 0;
    virtual Transition row_select(RowIndex i, PageCall& at) = 0;

    virtual Transition row_step(RowIndex, CycleDir, PageCall&) { return Transition{}; }

    [[nodiscard]] virtual std::optional<Transition> row_answer(const PopupAnswer&, PageCall&) {
        return std::nullopt;
    }

    [[nodiscard]] virtual Footnote row_footnote(RowIndex, const PageView&) const {
        return Footnote{};
    }

    [[nodiscard]] virtual RowCount pinned() const noexcept { return RowCount{}; }

    [[nodiscard]] virtual std::optional<RowKey> preferred_focus(const PageView&) const noexcept {
        return std::nullopt;
    }

    [[nodiscard]] virtual bool remembers_focus() const noexcept { return true; }

    virtual void refresh(PageCall&) {}

    virtual infra::OptRef<IHdRewalk> rewalker() { return {}; }

    [[nodiscard]] virtual infra::Tally refusals() const noexcept { return infra::Tally{}; }

    [[nodiscard]] virtual ConnectDemand connect_demand() const { return ConnectDemand{}; }

    [[nodiscard]] virtual app::StatusDemand status_demand() const { return app::StatusDemand{}; }

    [[nodiscard]] virtual std::optional<Transition> answer(const PopupAnswer&, PageCall&) {
        return std::nullopt;
    }

    [[nodiscard]] virtual AskId held_ask() const noexcept { return AskId{}; }

    virtual void hold_ask(AskId) noexcept {}

    virtual Transition on_tick(PageCall&) { return Transition{}; }

    virtual void on_exit(PageCall&) noexcept {}

    virtual void on_focus_moved(PageCall&) {}

    [[nodiscard]] virtual bool holds_pairing() const { return false; }

    [[nodiscard]] virtual bool hub() const noexcept { return false; }

    [[nodiscard]] virtual bool rail() const noexcept { return false; }

    [[nodiscard]] virtual bool hub_icons() const noexcept { return hub() || rail(); }

protected:
    IHdPlan() = default;
    IHdPlan(const IHdPlan&) = default;
    IHdPlan& operator=(const IHdPlan&) = default;
};

}
