// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>

namespace mister::ui {

struct InfoWindowKnobs {
    std::chrono::seconds video{};
    std::chrono::seconds controller{};
    friend constexpr bool operator==(const InfoWindowKnobs&, const InfoWindowKnobs&) = default;
};

}
