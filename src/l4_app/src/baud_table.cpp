// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/baud_table.h"

#include <cstddef>
#include <optional>

#include "app/baud_token.h"

namespace mister::app {

BaudTable BaudTable::parse(std::string_view token) noexcept {
    BaudTable out{};
    for_each_baud(
        token,
        [&out](std::size_t slot, cores::BaudRate speed, std::optional<std::string_view>) {
            out.speed[slot] = speed;
        }
    );
    return out;
}

}
