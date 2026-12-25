// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/input/map_codec.h"
#include "svc/input/button_map.h"
#include "svc/card_dirs.h"
#include "svc/input/device_identity.h"

#include <cstdint>

#include "infra/prelude.h"
#include "input_rules.h"

namespace mister::svc::input {

std::string map_name(std::string_view core, const DeviceIdentity& id, MapKind kind, bool mod) {
    return rules::map_filename(core, id, kind, mod);
}

[[nodiscard]] Ex<MapWrite> encode_map(
    std::string_view core,
    const DeviceIdentity& id,
    const ButtonMap& map,
    bool mod
) {
    const std::size_t want = map_spec(map.kind).bytes;
    if (map.blob.size() != want) {

        return std::unexpected(
            Error{Errc::bad_format, ERR_SITE(), static_cast<std::uint32_t>(map.blob.size())}
        );
    }
    MapWrite w = locate_map(core, id, map.kind, mod);
    w.bytes = std::span<const std::byte>{map.blob};
    return w;
}

MapWrite locate_map(std::string_view core, const DeviceIdentity& id, MapKind kind, bool mod) {
    const std::string name = map_name(core, id, kind, mod);
    const rules::MapPaths paths = rules::map_paths(name, kind);

    MapWrite w{};

    if (!paths.fallback.empty()) {
        w.retire = svc::card_rel({svc::kConfigDir, paths.fallback});
    }

    w.rel = svc::card_rel({svc::kConfigDir, paths.primary});
    if (const std::string former = rules::port_map_filename(core, id, kind); !former.empty())
        w.port_copy = svc::card_rel({svc::kConfigDir, rules::map_paths(former, kind).primary});
    return w;
}

}
