// SPDX-License-Identifier: GPL-3.0-or-later
#include "pcm_block.h"

#include <utility>

#include "wires.h"

namespace mister::fw {

using namespace mister;

PcmBlock::PcmBlock(const BootParts& plat, Ground& ground, PcmWires& wires) noexcept
    : wires_(wires),
      ground_(ground),
      feeder_{wires_.feed_, wires_.commands_},
      companion_host_{ground.wakes.pcm_wake, ground.wakes.main_wake},
      pcm_fds_(open_fds_()),
      vfs_(plat.vfs) {}

PcmBlock::Parts PcmBlock::parts() noexcept {
    return Parts{
        .feeder = feeder_,
        .mailbox = wires_.mailbox_,
        .host = companion_host_,
    };
}

void PcmBlock::install_servants() noexcept {
    companion_host_.install(cores::make_servants(vfs_, ground_.clock, companion_host_.posts()));
}

std::optional<app::pcm::PcmMain> PcmBlock::make_main(const MainCx& cx) noexcept {
    if (!pcm_fds_)
        return std::nullopt;
    return std::optional<app::pcm::PcmMain>{
        std::in_place,
        app::pcm::PcmMain::Wiring{
            .feed = wires_.feed_,
            .commands = wires_.commands_,
            .pause = cx.wires.pauses.pcm(),
            .clock = ground_.clock,
            .vfs = infra::OptRef<const svc::Vfs>{vfs_},
            .mailbox = app::pcm::PcmMain::Mailbox{wires_.mailbox_, companion_host_}
        },
        std::move(*pcm_fds_)
    };
}

std::optional<xthread::SeatParkFds<SeatTag::Pcm>> PcmBlock::open_fds_() noexcept {
    auto fds = ground_.stops.open(ground_.wakes.pcm_wake);
    if (!fds) {
        ground_.verdict.refuse("T-PCM: ParkFds::create", fds.error());
        return std::nullopt;
    }
    return std::optional<xthread::SeatParkFds<SeatTag::Pcm>>{std::in_place, std::move(*fds)};
}

}
