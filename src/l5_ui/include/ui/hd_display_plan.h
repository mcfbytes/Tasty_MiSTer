// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <span>
#include <string_view>
#include <vector>

#include "app/hd_look.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_plan.h"
#include "ui/hd_rows/hd_action.h"
#include "ui/hd_rows/hd_ask_row.h"
#include "ui/hd_rows/hd_gated_row.h"
#include "ui/hd_rows/hd_push_row.h"
#include "svc/types.h"

namespace mister::ui {

class OsdStylePreference;
struct HdPlanInputs;
struct PageContext;

class HdDisplayPlan final : public IHdPlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdDisplayPlan(const HdPlanInputs& in);
    HdDisplayPlan(const HdDisplayPlan&) = delete;
    HdDisplayPlan& operator=(const HdDisplayPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    void refresh(const SystemFacts& facts, const SessionFacts& session) override;
    infra::Tally refusals() const noexcept override;
    [[nodiscard]] std::uint32_t commands_published() const noexcept;

private:
    [[nodiscard]] bool video_proc_shown_() const noexcept;

    class ClassicAction final : public IHdAction {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit ClassicAction(HdDisplayPlan& plan) noexcept : plan_(plan) {}

        Transition on_yes() override;

    private:
        HdDisplayPlan& plan_;
    };

    class LookRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        LookRow(HdDisplayPlan& plan, app::HdLookField field, std::string_view label) noexcept
            : plan_(plan),
              field_(field),
              label_(label) {}

        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;
        Transition step(CycleDir dir, const RowCx&) override;

    private:
        HdDisplayPlan& plan_;
        app::HdLookField field_;
        std::string_view label_;
    };

    PageContext& ctx_;
    OsdStylePreference& style_;
    infra::Tally refusals_{};
    std::uint32_t published_ = 0;
    ClassicAction classic_{*this};
    HdAskRow style_row_;
    LookRow layout_row_{*this, app::HdLookField::Layout, "Layout"};
    LookRow colors_row_{*this, app::HdLookField::Colors, "Colors"};
    LookRow display_row_{*this, app::HdLookField::GameDisplay, "Game display"};
    LookRow opacity_row_{*this, app::HdLookField::Opacity, "Menu opacity"};

    bool video_proc_ = false;
    HdPushRow video_proc_row_{
        HdPushRow::Spec{.label = "Video processing", .page = PageId::VideoProc}
    };
    HdGatedRow video_proc_gate_{video_proc_row_, video_proc_};
    std::vector<std::reference_wrapper<IRow>> refs_;
};

}
