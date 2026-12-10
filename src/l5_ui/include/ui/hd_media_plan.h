// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string_view>
#include <vector>

#include "app/hd/page_description.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/save_trigger.h"
#include "proto/types.h"
#include "ui/hd_plan.h"
#include "ui/hd_rewalk.h"
#include "ui/hd_page0_walk.h"
#include "ui/place_facts.h"
#include "ui/slot_focus.h"

namespace mister::ui {

class NowPlaying;
class OptionItem;
struct CoreVerbs;
struct HdPlanInputs;
struct PageContext;

class HdMediaPlan final : public IHdPlan, public IHdRewalk {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit HdMediaPlan(const HdPlanInputs& in);
    HdMediaPlan(const HdMediaPlan&) = delete;
    HdMediaPlan& operator=(const HdMediaPlan&) = delete;

    PageId id() const override;
    std::string_view title() const override;
    std::span<const std::reference_wrapper<IRow>> rows() const override;
    infra::OptRef<IHdRewalk> rewalker() override;
    void rewalk(const proto::ItemTable& table, const BuildEnv& env) override;
    infra::Tally refusals() const noexcept override;
    [[nodiscard]] infra::Tally commands_published() const noexcept;

private:
    class SlotRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        SlotRow(HdMediaPlan& plan, const OptionItem& item, proto::FileRowId row) noexcept
            : plan_(plan),
              item_(item),
              row_(row) {}

        std::optional<RowKey> key() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdMediaPlan& plan_;
        const OptionItem& item_;
        proto::FileRowId row_;
    };

    class SaveMemoryRow final : public IRow {
        TASTY_SEAT_RESIDENT(Ui);

    public:
        explicit SaveMemoryRow(HdMediaPlan& plan) noexcept : plan_(plan) {}

        bool shown() const override;
        app::hd::PageDescription::Row describe(const RowCx&) const override;
        Transition select(const RowCx&) override;

    private:
        HdMediaPlan& plan_;
    };

    void walk_(const proto::ItemTable& table, const BuildEnv& env);

    [[nodiscard]] app::hd::PageDescription::Row slot_row_(
        const OptionItem& it,
        proto::FileRowId row
    ) const;
    Transition save_memory_();

    PageContext& ctx_;
    const NowPlaying& now_playing_;
    const CoreVerbs& verbs_;
    const bool front_end_;
    const PlaceFacts facts_;
    proto::BindGeneration conf_gen_{};
    HdPage0Walk page0_;
    std::vector<SlotRow> rows_;
    std::optional<proto::SaveTrigger> save_{};
    bool save_asked_ = false;
    SaveMemoryRow save_row_{*this};
    std::vector<std::reference_wrapper<IRow>> refs_;
    infra::Tally refusals_{};
    infra::Tally published_{};
};

}
