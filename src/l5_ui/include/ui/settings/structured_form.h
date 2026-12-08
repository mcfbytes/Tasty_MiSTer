// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "svc/config/setting_value.h"
#include "ui/settings/structured_field.h"
#include "ui/types.h"

namespace mister::ui {

class IStructuredForm {
public:
    virtual ~IStructuredForm() = default;

    [[nodiscard]] virtual RowSpan<StructuredField> fields() noexcept = 0;
    [[nodiscard]] virtual RowSpan<const StructuredField> fields() const noexcept = 0;

    [[nodiscard]] virtual bool shown(RowIndex at) const noexcept {
        (void)at;
        return true;
    }

    [[nodiscard]] virtual std::optional<svc::SettingValue> compose() const = 0;

protected:
    IStructuredForm() = default;
    IStructuredForm(const IStructuredForm&) = default;
    IStructuredForm& operator=(const IStructuredForm&) = default;
};

}
