// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <span>
#include <string>
#include <string_view>

#include "infra/error.h"
#include "infra/prelude.h"
#include "svc/input/map_kind.h"

namespace mister::svc::input {

struct DeviceIdentity;
struct ButtonMap;

[[nodiscard]] std::string map_name(
    std::string_view core,
    const DeviceIdentity& id,
    MapKind kind,
    bool mod
);

struct MapWrite {
    std::string rel;
    std::string retire;

    std::string port_copy;
    std::span<const std::byte> bytes;
};

[[nodiscard]] Ex<MapWrite> encode_map(
    std::string_view core,
    const DeviceIdentity& id,
    const ButtonMap& map,
    bool mod
);

[[nodiscard]] MapWrite locate_map(
    std::string_view core,
    const DeviceIdentity& id,
    MapKind kind,
    bool mod
);

}
