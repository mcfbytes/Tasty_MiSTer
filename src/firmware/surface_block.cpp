// SPDX-License-Identifier: GPL-3.0-or-later
#include "surface_block.h"

namespace mister::fw {

SurfaceBlock::SurfaceBlock(
    const app::OsdGrantCell& grant,
    app::OsdRouteCell& route,
    app::OsdLeaseCell& lease,
    SurfaceWires& wires
) noexcept
    : wires_(wires),
      lw_osd_(
          app::LwOsdEndpoint::Wiring{
              .grant = grant,
              .route = route,
              .lease = lease,
              .surface = wires_.surface()
          }
      ),
      ocram_osd_(
          app::OcramOsdEndpoint::Wiring{
              .grant = grant,
              .route = route,
              .lease = lease,
              .surface = wires_.surface()
          }
      ) {}

SurfaceBlock::Parts SurfaceBlock::parts() noexcept {
    return Parts{.wire = wires_.wire(), .endpoints = app::OsdEndpoints{osd_endpoints_}};
}

}
