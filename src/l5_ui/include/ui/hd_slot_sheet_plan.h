// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>

#include "app/hd/page_description.h"
#include "app/slot_occupancy.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/hd_plan.h"
#include "ui/hd_rewalk.h"
#include "ui/hd_page0_walk.h"
#include "ui/options_model.h"
#include "ui/placer.h"
#include "ui/slot_focus.h"
#include "ui/slot_pick_host.h"
#include "ui/types.h"
#include "svc/types.h"

namespace mister::ui {

class NowPlaying;
class OptionItem;
struct CoreVerbs;
struct HdPlanInputs;
struct PageContext;

class HdSlotSheetPlan final : public IHdPlan, public IHdRewalk {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdSlotSheetPlan(const HdPlanInputs& in);
    HdSlotSheetPlan(const HdSlotSheetPlan&) = delete;
    HdSlotSheetPlan& operator=(const HdSlotSheetPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    infra::OptRef<IHdRewalk> rewalker() override;
    void rewalk(const proto::ItemTable& table, const BuildEnv& env) override;
    infra::Tally refusals() const noexcept override;
    [[nodiscard]] std::uint32_t commands_published() const noexcept;

private:
    class HeldRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit HeldRow(HdSlotSheetPlan& plan) noexcept : plan_(plan) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdSlotSheetPlan& plan_;
    };

    class ChooseRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit ChooseRow(HdSlotSheetPlan& plan) noexcept : plan_(plan) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdSlotSheetPlan& plan_;
    };

    class RecentFilesRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit RecentFilesRow(HdSlotSheetPlan& plan) noexcept : plan_(plan) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdSlotSheetPlan& plan_;
    };

    class EjectRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit EjectRow(HdSlotSheetPlan& plan) noexcept : plan_(plan) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdSlotSheetPlan& plan_;
    };

    class ForgetRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit ForgetRow(HdSlotSheetPlan& plan) noexcept : plan_(plan) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdSlotSheetPlan& plan_;
    };

    void walk_(const proto::ItemTable& table, const BuildEnv& env);

    [[nodiscard]] bool has_slot_() const noexcept {
        return slot_.has_value() && picks_.has_value();
    }

    [[nodiscard]] bool ejectable_() const;

    [[nodiscard]] std::optional<app::SlotHolding> held_() const;
    Transition forget_();

    PageContext& ctx_;
    const NowPlaying& now_playing_;
    const CoreVerbs& verbs_;
    const bool front_end_;
    const std::optional<proto::FileRowId> focus_;
    SlotPickHost::Env env_;
    HdPage0Walk page0_;
    std::optional<SlotPickHost> picks_;
    infra::OptRef<const OptionItem> slot_{};
    std::string title_;
    bool has_recent_ = false;
    infra::Tally refusals_{};

    HeldRow held_row_{*this};
    ChooseRow choose_{*this};
    RecentFilesRow recent_{*this};
    EjectRow eject_{*this};
    ForgetRow forget_row_{*this};
    std::array<std::reference_wrapper<IRow>, 5>
        refs_{held_row_, choose_, recent_, eject_, forget_row_};
};

}
