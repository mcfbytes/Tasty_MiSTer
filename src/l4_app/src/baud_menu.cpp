// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/baud_menu.h"

#include <cstddef>
#include <optional>
#include <string_view>

#include "app/baud_token.h"

namespace mister::app {

BaudMenu BaudMenu::of(const BaudTable& table, std::string_view token) noexcept {
    BaudMenu out{};
    for (std::size_t i = 0; i < table.speed.size(); ++i) {
        out.choices_[i].speed = table.speed[i];
        (void)out.choices_[i].label.assign(table.speed[i].text().view());
    }
    for_each_baud(
        token,
        [&out](std::size_t slot, cores::BaudRate speed, std::optional<std::string_view> label) {
            if (label && out.choices_[slot].speed == speed)
                (void)out.choices_[slot].label.assign(*label);
        }
    );
    return out;
}

}
