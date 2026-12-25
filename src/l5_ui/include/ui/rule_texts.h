// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "infra/seat.h"
#include "svc/input/advanced_map.h"
#include "svc/input/device_index_maps.h"
#include "svc/types.h"
#include "ui/joymap_prompt.h"
#include "ui/types.h"

namespace mister::ui {

[[nodiscard]] std::string rule_codes_text(
    std::span<const svc::EvdevCode> codes,
    const svc::input::DeviceIndexMaps& numbering
);

[[nodiscard]] std::string centred_codes_text(
    std::span<const svc::EvdevCode> codes,
    const svc::input::DeviceIndexMaps& numbering
);

class CoreButtonNames {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Listed {
        svc::JoyMask bit{};
        std::string_view name{};
    };

    explicit CoreButtonNames(std::string_view j_names);

    [[nodiscard]] std::vector<Listed> listed() const;

    [[nodiscard]] std::string text_of(svc::JoyMask held) const;

    [[nodiscard]] svc::JoyMask beside(svc::JoyMask held, CycleDir dir) const;

private:
    std::vector<JoyMapPrompt> names_;
};

[[nodiscard]] std::string rule_line_text(
    const svc::input::AdvancedRule& rule,
    const CoreButtonNames& buttons,
    const svc::input::DeviceIndexMaps& numbering
);

[[nodiscard]] std::string info_box_line(std::string_view text);
[[nodiscard]] std::string info_box_top();
[[nodiscard]] std::string info_box_bottom();

}
