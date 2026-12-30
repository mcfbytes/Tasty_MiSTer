// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string>

#include "ui/option_item.h"

namespace mister::ui {

class ManualItem final : public OptionItem {
    TASTY_SEAT_RESIDENT(Ui);

public:
    ManualItem() noexcept : OptionItem(Kind::Manual) {}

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

    std::string rel_;
};

}
