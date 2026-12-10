// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <span>
#include <string_view>
#include <vector>

#include "app/video_filter_desk.h"
#include "infra/fixed_str.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/browser_host.h"
#include "ui/hd_plan.h"
#include "ui/hd_rows/hd_action.h"
#include "ui/hd_rows/hd_ask_row.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

class HdVideoProcPlan final : public IHdPlan, public IBrowserHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdVideoProcPlan(const HdPlanInputs& in);
    HdVideoProcPlan(const HdVideoProcPlan&) = delete;
    HdVideoProcPlan& operator=(const HdVideoProcPlan&) = delete;
    ~HdVideoProcPlan() override;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    infra::Tally refusals() const noexcept override;

    Transition on_picked(const BrowserEntry& e, std::string_view path) override;
    Transition on_cancel() override;

private:
    enum class Role : std::uint8_t {
        Preset,
        SlotMode,
        SlotFile,
        Gamma,
        GammaFile,
        Mask,
        MaskFile,
        Reset
    };

    class ResetAction final : public IHdAction {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit ResetAction(HdVideoProcPlan& plan) noexcept : plan_(plan) {}

        Transition on_yes() override;

    private:
        HdVideoProcPlan& plan_;
    };

    using Desk = app::VideoFilterDesk;

    class DeskRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        DeskRow(
            HdVideoProcPlan& plan,
            std::string_view label,
            Role role,
            Desk::VFilter slot,
            bool steps
        ) noexcept
            : plan_(plan),
              label_(label),
              role_(role),
              slot_(slot),
              steps_(steps) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx& cx) override;
        Transition step(CycleDir dir, const RowCx&) override;

    private:
        HdVideoProcPlan& plan_;
        std::string_view label_;
        Role role_;
        Desk::VFilter slot_;
        bool steps_;
    };

    [[nodiscard]] infra::OptRef<Desk> desk_() const noexcept;
    [[nodiscard]] bool stippled_(Role role, Desk::VFilter slot) const;
    [[nodiscard]] std::string_view value_(Role role, Desk::VFilter slot) const;
    void step_(Role role, Desk::VFilter slot, bool forward);
    Transition select_(Role role, Desk::VFilter slot, const RowCx& cx);
    Transition open_picker_(Role role, Desk::VFilter slot);

    PageContext& ctx_;
    infra::OptRef<Desk> desk_ref_;
    infra::FixedStr<96, infra::StrFit::Clip> title_{};
    ResetAction reset_action_{*this};
    HdAskRow reset_ask_;
    Role picking_ = Role::Preset;
    Desk::VFilter picking_slot_ = Desk::VFilter::Horz;
    infra::Tally refusals_{};
    std::vector<DeskRow> deskrows_;
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
