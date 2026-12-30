// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>

#include "app/map_sources.h"
#include "infra/opt_ref.h"

namespace mister::svc {
class ConfigSnapshot;
}

namespace mister::ui {

struct PageContext;

struct EngineCore {
    std::string core;
    std::string j_names;
};

[[nodiscard]] EngineCore engine_core_of(const PageContext& ctx);

[[nodiscard]] app::MapSources map_sources(const PageContext& ctx);

[[nodiscard]] infra::OptRef<const svc::ConfigSnapshot> autofire_rates_of(const PageContext& ctx);

}
