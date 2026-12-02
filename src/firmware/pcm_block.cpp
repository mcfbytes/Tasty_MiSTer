// SPDX-License-Identifier: GPL-3.0-or-later
#include "pcm_block.h"

#include <utility>

namespace mister::fw {

using namespace mister;

PcmBlock::PcmBlock(
    const BootParts& plat,
    os::MonotonicClock& clock,
    xthread::WakeFlag& main_wake,
    OpenVerdict& verdict
) noexcept
    : pcm_feeder_{clock, pcm_commands_, pcm_wake_, infra::OptRef<const svc::Vfs>{plat.vfs}},
      pcm_main_(open_main_(main_wake, verdict)),
      vfs_(plat.vfs),
      clock_(clock) {}

PcmBlock::Parts PcmBlock::parts() noexcept {
    return Parts{
        .feeder = pcm_feeder_,
        .mailbox = mailbox_relay_,
        .host = companion_host_,
        .main = pcm_main_ ? infra::OptRef<app::pcm::PcmMain>{*pcm_main_}
                          : infra::OptRef<app::pcm::PcmMain>{},
    };
}

void PcmBlock::install_servants() noexcept {
    companion_host_.install(cores::make_servants(vfs_, clock_));
}

void PcmBlock::open_seat(ThreadAssembly::SeatMains& mains) noexcept {
    mains.bind(&seated(pcm_main_, "T-PCM bound past a refused open"));
}

std::optional<app::pcm::PcmMain> PcmBlock::open_main_(
    xthread::WakeFlag& main_wake,
    OpenVerdict& verdict
) noexcept {
    if (auto fds = xthread::ParkFds::create(pcm_wake_); !fds) {
        verdict.refuse("T-PCM: ParkFds::create", fds.error());
        return std::nullopt;
    } else {
        return std::optional<app::pcm::PcmMain>{
            std::in_place,
            pcm_feeder_,
            std::move(*fds),
            pcm_commands_,
            app::pcm::PcmMain::Mailbox{mailbox_relay_, companion_host_},
            infra::OptRef{main_wake}
        };
    }
}

}
