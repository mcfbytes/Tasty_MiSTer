// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/osd_wire.h"
#include "hal/board_link.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/osd_surface.h"

namespace mister::fw {

struct SurfaceWires {
    TASTY_SEAT_EXEMPT(boot);

    explicit SurfaceWires(hal::ISpiTransport& link) noexcept;
    SurfaceWires(const SurfaceWires&) = delete;
    SurfaceWires& operator=(const SurfaceWires&) = delete;

    proto::OsdSurface surface_;
    app::OsdWire wire_;

    [[nodiscard]] app::OsdWire& wire() noexcept { return wire_; }

    [[nodiscard]] proto::OsdSurface& surface() noexcept { return surface_; }
};

}
