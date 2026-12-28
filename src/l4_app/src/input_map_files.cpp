// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/input_map_files.h"

#include <string>
#include <utility>

#include "app/map_sources.h"
#include "app/recents/ui_write_lane.h"
#include "app/recents/verdict_sinks.h"
#include "svc/input/device_identity.h"
#include "svc/input/map_store.h"
#include "svc/vfs.h"

namespace mister::app {

using recents::UiWriteLane;
using svc::input::ButtonMap;
using svc::input::DeviceIdentity;
using svc::input::MapKind;
using svc::input::MapStore;

std::optional<ButtonMap> read_input_map(
    MapKind kind,
    std::string_view core,
    const DeviceIdentity& id,
    const MapSources& from,
    bool mod
) {
    if (from.writes) {
        const MapStore::Write names = MapStore::locate(core, id, kind, mod);
        const auto armed = from.writes->peek(names.rel);
        if (!armed)
            return std::nullopt;
        if (!armed->empty()) {
            ButtonMap map;
            map.kind = kind;
            map.blob.assign(armed->begin(), armed->end());
            return map;
        }

        if (from.writes->pending(names.rel))
            return std::nullopt;
    }
    if (!from.files)
        return std::nullopt;
    auto loaded = MapStore{*from.files}.load(core, id, kind, mod);
    if (!loaded)
        return std::nullopt;
    return std::move(*loaded);
}

bool arm_input_map(
    const ButtonMap& map,
    std::string_view core,
    const DeviceIdentity& id,
    UiWriteLane& writes,
    bool mod
) {
    const auto encoded = MapStore::encode(core, id, map, mod);
    return encoded
        && writes.arm(
            UiWriteLane::Target{.rel = encoded->rel, .retire = encoded->retire},
            encoded->bytes,
            recents::VerdictSink::Maps
        );
}

bool arm_input_map_removal(
    MapKind kind,
    std::string_view core,
    const DeviceIdentity& id,
    UiWriteLane& writes,
    bool mod
) {
    const MapStore::Write names = MapStore::locate(core, id, kind, mod);

    const std::string& other = names.port_copy.empty() ? names.retire : names.port_copy;
    return writes
        .arm_remove(
            UiWriteLane::Target{.rel = names.rel, .retire = other},
            recents::VerdictSink::Maps
        )
        .has_value();
}

}
