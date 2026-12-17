// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <string_view>

#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/input/map_codec.h"
#include "svc/input/map_kind.h"
#include "svc/input/packed_keys.h"

namespace mister::svc {
class Vfs;
}

namespace mister::svc::input {

struct DeviceIdentity;
struct ButtonMap;

class MapStore {

public:
    MapStore() noexcept = default;

    explicit MapStore(const Vfs& vfs) noexcept : vfs_(vfs) {}

    static std::string filename(
        std::string_view core,
        const DeviceIdentity& id,
        MapKind kind,
        bool mod
    ) {
        return map_name(core, id, kind, mod);
    }

    infra::OptRef<const Vfs> storage() const noexcept { return vfs_; }

    [[nodiscard]] Ex<ButtonMap> load(
        std::string_view core,
        const DeviceIdentity& id,
        MapKind kind,
        bool mod
    ) const;

    [[nodiscard]] Ex<WireWords> load_joy_words(
        std::string_view core,
        const DeviceIdentity& id,
        bool mod
    ) const;

    using Write = MapWrite;

    [[nodiscard]] static Ex<Write> encode(
        std::string_view core,
        const DeviceIdentity& id,
        const ButtonMap& map,
        bool mod
    ) {
        return encode_map(core, id, map, mod);
    }

    [[nodiscard]] static Write locate(
        std::string_view core,
        const DeviceIdentity& id,
        MapKind kind,
        bool mod
    ) {
        return locate_map(core, id, kind, mod);
    }

private:
    infra::OptRef<const Vfs> vfs_;
};

}
