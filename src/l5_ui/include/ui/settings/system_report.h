// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <string_view>

#include "infra/seat.h"

namespace mister::ui {

struct PageContext;

class SystemReport {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr std::string_view kDirRel = "logs";

    [[nodiscard]] static std::string compose(const PageContext& ctx);
    [[nodiscard]] static std::string file_rel(const PageContext& ctx);
};

}
