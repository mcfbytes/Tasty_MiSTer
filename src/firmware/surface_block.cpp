// SPDX-License-Identifier: GPL-3.0-or-later
#include "surface_block.h"

namespace mister::fw {

SurfaceBlock::SurfaceBlock(
    const app::OsdGrantCell& grant,
    app::OsdRouteCell& route,
    app::OsdLeaseCell& lease,
    hal::ISpiTransport& link
) noexcept
    : osd_wire_{surface_, link},
      lw_osd_(
          app::LwOsdEndpoint::Wiring{
              .grant = grant,
              .route = route,
              .lease = lease,
              .surface = surface_
          }
      ),
      ocram_osd_(
          app::OcramOsdEndpoint::Wiring{
              .grant = grant,
              .route = route,
              .lease = lease,
              .surface = surface_
          }
      ) {}

SurfaceBlock::Parts SurfaceBlock::parts() noexcept {
    return Parts{.wire = osd_wire_, .endpoints = app::OsdEndpoints{osd_endpoints_}};
}

}
