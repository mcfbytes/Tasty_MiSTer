// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/mac/ring_ether_setup.h"

#include <array>

#include "cores/mac/ring_ether_window.h"
#include "infra/indexed_array.h"
#include "proto/status_word.h"

namespace mister::cores::mac {

constinit const RingEtherSetup kRingEtherSetup{};

namespace {

constexpr std::array<std::string_view, 8> kInterfaces{{{}, "eth0", "eth1", "wlan0", "tap0"}};

}

NicChoice RingEtherSetup::choice(const proto::StatusWord& status) const noexcept {
    const proto::FieldValue link = status.field(kInterface);
    return NicChoice{.link = link, .on = !infra::at_index(kInterfaces, link).empty()};
}

NicSetupVerdict RingEtherSetup::compose(
    const NicChoice& choice,
    const svc::Vfs&,
    std::string_view,
    svc::NicCardSetup& out
) const {
    if (!choice.on)
        return NicSetupVerdict::NoCard;

    out.station = {};
    out.rom_bytes = {};
    (void)out.iface.assign(infra::at_index(kInterfaces, choice.link));
    return NicSetupVerdict::Ready;
}

infra::OptRef<const hal::FabricRegion> RingEtherSetup::window() const noexcept {
    return infra::OptRef<const hal::FabricRegion>{kRingEtherWindows[0].region};
}

}
