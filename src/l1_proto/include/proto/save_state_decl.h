// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "hal/fabric_span.h"
#include "hal/types.h"

namespace mister::proto {

struct SaveStateDecl {

    static constexpr std::uint32_t kMaxBytes = 128u * 1024u * 1024u;

    hal::FabricAddr base;
    std::uint32_t size;

    [[nodiscard]] constexpr bool within(hal::FabricSpan aperture) const noexcept {
        if (size == 0u || size > kMaxBytes)
            return false;

        if (aperture.empty() || base < aperture.base)
            return false;
        const hal::FabricAddr last = base.advanced(size);

        return last >= base && last < aperture.end;
    }
};

}
