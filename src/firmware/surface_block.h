// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <functional>

#include "app/lw_osd_endpoint.h"
#include "app/ocram_osd_endpoint.h"
#include "app/osd_endpoint.h"
#include "app/osd_grant.h"
#include "app/osd_route.h"
#include "app/osd_wire.h"
#include "hal/board_link.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/osd_surface.h"

namespace mister::fw {

class SurfaceBlock {
    TASTY_SEAT_EXEMPT(boot);

public:
    struct Parts {
        app::OsdWire& wire;
        app::OsdEndpoints endpoints;
    };

    SurfaceBlock(
        const app::OsdGrantCell& grant,
        app::OsdRouteCell& route,
        app::OsdLeaseCell& lease,
        hal::ISpiTransport& link
    ) noexcept;
    SurfaceBlock(const SurfaceBlock&) = delete;
    SurfaceBlock& operator=(const SurfaceBlock&) = delete;

    [[nodiscard]] Parts parts() noexcept;

    [[nodiscard]] app::OsdWire& wire() noexcept { return osd_wire_; }

    [[nodiscard]] app::OsdEndpoints endpoints() noexcept { return osd_endpoints_; }

private:
    proto::OsdSurface surface_;
    app::OsdWire osd_wire_;
    app::LwOsdEndpoint lw_osd_;
    app::OcramOsdEndpoint ocram_osd_;

    const std::array<std::reference_wrapper<app::OsdEndpoint>, 2> osd_endpoints_{
        lw_osd_,
        ocram_osd_
    };
};

}
