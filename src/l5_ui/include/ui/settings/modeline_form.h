// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>

#include "infra/message_sum.h"
#include "infra/seat.h"
#include "ui/settings/structured_form.h"

namespace mister::ui {

class ModelineForm final : public IStructuredForm {
    TASTY_SEAT_RESIDENT(Ui);

public:
    enum class At : std::uint8_t {
        Form,
        Width,
        Height,
        Refresh,
        Timing,
        HActive,
        HFront,
        HSync,
        HBack,
        VActive,
        VFront,
        VSync,
        VBack,
        Clock,
        HPolarity,
        VPolarity,
        kCount,
    };

    explicit ModelineForm(std::string_view current);

    RowSpan<StructuredField> fields() noexcept override;
    RowSpan<const StructuredField> fields() const noexcept override;
    bool shown(RowIndex at) const noexcept override;
    std::optional<svc::SettingValue> compose() const override;

private:
    [[nodiscard]] StructuredField& f(At at) noexcept;
    [[nodiscard]] const StructuredField& f(At at) const noexcept;
    [[nodiscard]] bool calculated() const noexcept;
    void load(std::string_view current);

    std::array<StructuredField, infra::ordinal(At::kCount)> fields_;
};

}
