// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

namespace mister::ui {

struct PageContext;

struct EngineCore {
    std::string core;
    std::string j_names;
};

[[nodiscard]] EngineCore engine_core_of(const PageContext& ctx);

}
