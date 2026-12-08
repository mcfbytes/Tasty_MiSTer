// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <optional>

#include "infra/seat.h"
#include "ui/settings/structured_form.h"

namespace mister::ui {

class EntryForm final : public IStructuredForm {
    TASTY_SEAT_RESIDENT(Ui);

public:
    enum class Addable : bool { No, Yes };

    explicit EntryForm(Addable addable);

    RowSpan<StructuredField> fields() noexcept override;
    RowSpan<const StructuredField> fields() const noexcept override;
    std::optional<svc::SettingValue> compose() const override;

private:
    std::array<StructuredField, 3> fields_;
    Addable addable_;
};

}
