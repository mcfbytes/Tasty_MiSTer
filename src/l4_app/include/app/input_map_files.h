// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string_view>

#include "infra/prelude.h"
#include "svc/input/button_map.h"
#include "svc/input/map_kind.h"

namespace mister::svc::input {
struct DeviceIdentity;
}

namespace mister::app::recents {
class UiWriteLane;
}

namespace mister::app {

struct MapSources;

[[nodiscard]] std::optional<svc::input::ButtonMap> read_input_map(
    svc::input::MapKind kind,
    std::string_view core,
    const svc::input::DeviceIdentity& id,
    const MapSources& from,
    bool mod = false
);

[[nodiscard]] bool arm_input_map(
    const svc::input::ButtonMap& map,
    std::string_view core,
    const svc::input::DeviceIdentity& id,
    recents::UiWriteLane& writes,
    bool mod = false
);

[[nodiscard]] bool arm_input_map_removal(
    svc::input::MapKind kind,
    std::string_view core,
    const svc::input::DeviceIdentity& id,
    recents::UiWriteLane& writes,
    bool mod = false
);

}
