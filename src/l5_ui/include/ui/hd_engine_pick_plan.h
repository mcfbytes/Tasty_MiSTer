// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <string_view>

#include "app/input/device_roster.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "ui/hd_engine_plan.h"

namespace mister::ui {

enum class EnginePick : std::uint8_t { Keyboards, LightGuns, Any };

class HdEnginePickPlan final : public HdEnginePlan {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Spec {
        PageId target = PageId::KbdMap;
        EnginePick pick = EnginePick::Any;
        std::string_view title;
        std::string_view none;
    };

    explicit HdEnginePickPlan(const Spec& spec);

    PageId id() const override {
        TASTY_SEAT_BODY(HdEnginePickPlan);
        return spec_.target;
    }

protected:
    bool row_shown(RowIndex row, const PageView& at) const override;
    app::hd::PageDescription::Row row_describe(RowIndex row, const PageView& at) const override;
    Transition row_select(RowIndex row, PageCall& at) override;
    std::string_view row_help(RowIndex at) const override;

private:
    [[nodiscard]] infra::OptRef<const app::input::RosterEntry> match_(
        RowIndex row,
        const PageView& at
    ) const;
    [[nodiscard]] bool any_match_(const PageView& at) const;

    Spec spec_;
};

}
