// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/manifests/megadrive.h"

#include <memory>
#include <string_view>

#include "cores/megadrive/megadrive_core.h"
#include "cores/megadrive/mdp_source.h"

namespace mister::cores::manifests {

static_assert(
    kMegaDriveServices[0].round_claim == RoundClaim::Always,
    "the 5 ms PCM tick claims each round it runs (no OSD row)"
);

std::unique_ptr<Core> make_megadrive(const CoreProfile& p, const CoreGrant& g) {
    return std::make_unique<megadrive::MegaDriveCore>(p, g.services);
}

std::unique_ptr<IPcmSource> make_mdplus_source(std::string_view rom_path, const ServantGrant& g) {
    if (rom_path.empty())
        return nullptr;
    return std::make_unique<megadrive::mdp::CueWavSource>(g.vfs, rom_path);
}

}
