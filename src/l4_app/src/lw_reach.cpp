// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/lw_reach.h"

#include "hal/types.h"

namespace mister::app {

std::optional<Error> outside_reach(os::MapLength reach, const proto::AxiLwDecl& decl) noexcept {
    const auto window = hal::LwExtent::of_length(reach);
    if (!window || !decl.offset.fits(*window, decl.size)) {
        return decl.offset.refusal(Errc::aperture_range, ERR_SITE());
    }
    return std::nullopt;
}

}
