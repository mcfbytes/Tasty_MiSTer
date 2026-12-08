// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <span>
#include <string>
#include <string_view>

#include "infra/seat.h"
#include "svc/config/setting_number.h"
#include "svc/config/setting_step.h"
#include "ui/types.h"

namespace mister::ui {

struct StructuredField {
    TASTY_SEAT_EXEMPT(component);

    std::string_view label{};
    svc::SettingNumber value{};
    svc::SettingNumber low{};
    svc::SettingNumber high{};
    svc::SettingStep step{1};
    std::span<const std::string_view> words{};
    bool hex = false;

    void load(std::string_view token) noexcept;

    void step_by(CycleDir dir) noexcept;

    [[nodiscard]] std::string ini_text() const;

    [[nodiscard]] std::string shown_text() const;

    [[nodiscard]] std::string_view word() const noexcept;
};

}
