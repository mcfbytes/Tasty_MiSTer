// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "infra/seat.h"
#include "svc/config.h"
#include "svc/config/field_ref.h"
#include "svc/config/setting_id.h"
#include "svc/config_snapshot.h"

namespace mister::svc {

class ConfigField {
public:
    TASTY_SEAT_EXEMPT(component);

    ConfigField(ConfigValues& snapshot, SettingId id) noexcept;

    void store(std::uint32_t bits) noexcept;

    void assign_string(std::string_view value) noexcept;

    void clear_slots() noexcept;
    void fill_first_empty_slot(std::string_view value) noexcept;

    void clear_count() noexcept;

    [[nodiscard]] std::optional<ConfigField> next_element() noexcept;

private:
    ConfigField(const FieldRef& field, const Option& row) noexcept : field_(field), row_(row) {}

    FieldRef field_;
    Option row_;
};

}
