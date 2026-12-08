// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <optional>
#include <string_view>

#include "infra/seat.h"
#include "ui/settings/structured_form.h"

namespace mister::ui {

class PairForm final : public IStructuredForm {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit PairForm(std::string_view current);

    RowSpan<StructuredField> fields() noexcept override;
    RowSpan<const StructuredField> fields() const noexcept override;
    std::optional<svc::SettingValue> compose() const override;

private:
    std::array<StructuredField, 2> fields_;
};

}
