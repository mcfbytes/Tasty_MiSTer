// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/types.h"
#include "ui/hd_rows/hd_row_plan.h"
#include "ui/hd_rows/hd_action.h"
#include "ui/hd_rows/hd_value_row.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/setting_host.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

struct HdPlayersState final : public ISettingHost {
    TASTY_SEAT_RESIDENT(Ui);

    explicit HdPlayersState(const HdPlanInputs& in);
    HdPlayersState(const HdPlayersState&) = delete;
    HdPlayersState& operator=(const HdPlayersState&) = delete;

    Shown shown(svc::SettingId id, const PageView& at) const override;
    void step(svc::SettingId id, CycleDir dir, PageCall& at) override;
    Transition open(svc::SettingId id, PageCall& at) override;
    void refuse() override;
    void set(svc::SettingId id, const svc::SettingEdit& edit, PageCall& at) override;

    class ResetAction final : public IHdActionOf<HdPlayersState> {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        Transition on_yes(HdPlayersState& s, PageCall& at) override;
    };

    SettingAccess access_;
    infra::Tally refusals_{};
    bool absent_ = true;
    enum class Gate : std::uint8_t { Absent };

    [[nodiscard]] bool open(Gate) const noexcept {
        TASTY_SEAT_BODY(HdPlayersState);
        return absent_;
    }
};

class HdPlayersPlan final : public HdRowPlan<HdPlayersState> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    Footnote row_footnote(RowIndex i, const PageView& at) const override;
    explicit HdPlayersPlan(const HdPlanInputs& in);
    HdPlayersPlan(const HdPlayersPlan&) = delete;
    HdPlayersPlan& operator=(const HdPlayersPlan&) = delete;
    PageId id() const override;
    std::string_view title() const override;
    infra::Tally refusals() const noexcept override;
    std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at) override;

    void refresh(PageCall& at) override;

private:
    class HolderRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit HolderRow(svc::PlayerIndex player) noexcept : player_(player) {}

        app::hd::PageDescription::Row describe(const RowView& cx) const override;
        Transition select(const RowCx& cx) override;

    private:
        svc::PlayerIndex player_;
    };
};

}
