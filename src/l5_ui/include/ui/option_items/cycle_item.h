// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "ui/option_item.h"

namespace mister::ui {

class CycleItem final : public OptionItem {
    TASTY_SEAT_RESIDENT(Ui);

public:
    CycleItem() noexcept : OptionItem(Kind::Cycle) {}

    [[nodiscard]] std::optional<BitField> cycle_field() const noexcept override {
        TASTY_SEAT_BODY(CycleItem);
        return bits;
    }

    [[nodiscard]] std::string_view shown_value(const Look& look) const;

private:
    Carry on_build(const Source& in, const BuildEnv& env) override;
    std::string on_compose(const Look& look) const override;
    std::optional<app::hd::PageDescription::Row> on_describe(const Look& look) const override;
    Transition on_select(IOptionHost& host, PageCall& at) const override;
    Transition on_step(
        CycleDir dir,
        proto::FieldValue value,
        IOptionHost& host,
        PageCall& at
    ) const override;
};

}
