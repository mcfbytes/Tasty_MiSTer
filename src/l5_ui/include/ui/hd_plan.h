// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string_view>

#include "app/host_vitals.h"
#include "infra/opt_ref.h"
#include "infra/tally.h"
#include "ui/connect_demand.h"
#include "ui/footnote.h"
#include "ui/page_facts.h"
#include "ui/types.h"
#include "ui/row.h"
#include "ui/transition.h"
#include "ui/page_id.h"
#include "svc/types.h"

namespace mister::ui {

class IHdRewalk;
struct SystemFacts;
struct SessionFacts;

class IHdPlan {
public:
    virtual ~IHdPlan() = default;

    [[nodiscard]] virtual PageId id() const = 0;

    [[nodiscard]] virtual PageFacts facts() const { return kDefaultPageFacts; }

    [[nodiscard]] virtual std::string_view title() const = 0;

    [[nodiscard]] virtual std::span<const std::reference_wrapper<IRow>> rows() const = 0;

    [[nodiscard]] virtual RowCx row_cx() const { return RowCx{}; }

    [[nodiscard]] virtual RowCount pinned() const noexcept { return RowCount{}; }

    [[nodiscard]] virtual Footnote footnote(const IRow& focused) const {
        (void)focused;
        return Footnote{};
    }

    [[nodiscard]] virtual std::optional<RowKey> preferred_focus() const noexcept {
        return std::nullopt;
    }

    [[nodiscard]] virtual bool remembers_focus() const noexcept { return true; }

    virtual void refresh(const SystemFacts& facts, const SessionFacts& session) {
        (void)facts;
        (void)session;
    }

    virtual infra::OptRef<IHdRewalk> rewalker() { return {}; }

    [[nodiscard]] virtual infra::Tally refusals() const noexcept { return infra::Tally{}; }

    [[nodiscard]] virtual ConnectDemand connect_demand() const { return ConnectDemand{}; }

    [[nodiscard]] virtual app::StatusDemand status_demand() const { return app::StatusDemand{}; }

    virtual Transition on_tick() { return Transition{}; }

    virtual void on_focus_moved() {}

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
