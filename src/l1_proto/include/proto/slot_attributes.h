// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "proto/media_access.h"
#include "proto/track_shape.h"
#include "proto/types.h"

namespace mister::proto {

enum class MountClass : std::uint8_t { Image, Save };

struct SlotAttributes {
    bool writable = false;
    bool growable = false;
    bool deferred_create = false;
    MountClass mount = MountClass::Image;

    FileSize channel_bytes{};

    TrackShape track{};

    [[nodiscard]] static constexpr SlotAttributes at_mount(
        MountClass mount,
        bool exists,
        MediaAccess access = MediaAccess::ReadWrite
    ) noexcept {
        const bool save = mount == MountClass::Save;
        const bool barred = exists && access == MediaAccess::ReadOnly;
        return SlotAttributes{
            .writable = (save || exists) && !barred,
            .growable = save,
            .deferred_create = save && !exists,
            .mount = mount
        };
    }

    friend constexpr bool operator==(const SlotAttributes&, const SlotAttributes&) = default;
};

}
