// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "infra/byte_count.h"
#include "infra/seat.h"
#include "svc/config/setting_id.h"
#include "ui/settings/setting_layout.h"

namespace mister::ui {

class SettingSearch {
    TASTY_SEAT_RESIDENT(Ui);

public:
    enum class Field : std::uint8_t { LabelStart, Label, IniKey, Synonym, Help };

    struct Hit {
        svc::SettingId id = svc::SettingId::kCount;
        Field field = Field::Help;
        StatusSetting status = StatusSetting::kCount;
        friend constexpr bool operator==(Hit, Hit) = default;
    };

    static constexpr infra::ByteCount kMinText{2};

    [[nodiscard]] static bool too_short(std::string_view text) noexcept {
        TASTY_SEAT_BODY(SettingSearch);
        return infra::ByteCount::of(text.size()) < kMinText;
    }

    [[nodiscard]] static std::vector<Hit> matching(std::string_view text);

    [[nodiscard]] static std::string path_of(svc::SettingId id);

    [[nodiscard]] static std::string path_of(StatusSetting status);
};

}
