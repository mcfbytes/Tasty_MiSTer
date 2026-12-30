// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/mac/quadra_ether_setup.h"

#include <array>
#include <cstddef>

#include "infra/indexed_array.h"
#include "proto/status_word.h"
#include "svc/nic_mac.h"

namespace mister::cores::mac {

constinit const QuadraEtherSetup kQuadraEtherSetup{};

namespace {

constexpr std::array<std::string_view, 4> kInterfaces{"eth0", "eth1", "wlan0", "tap0"};

constexpr svc::MacAddress kStation{
    .bytes = {
        std::byte{0x08},
        std::byte{0x00},
        std::byte{0x07},
        std::byte{0x4D},
        std::byte{0x51},
        std::byte{0x00}
    }
};

}

NicChoice QuadraEtherSetup::choice(const proto::StatusWord& status) const noexcept {
    const bool on = status.has(kEthernet);
    return NicChoice{.link = status.field(kInterface), .on = on, .fitted = on};
}

NicSetupVerdict QuadraEtherSetup::compose(
    const NicChoice& choice,
    const svc::Vfs&,
    std::string_view,
    svc::NicCardSetup& out
) const {
    out.station = kStation;
    out.addresses = svc::GuestAddressBits::Bits32;
    out.rom_bytes = {};

    (void)out.iface.assign(infra::at_index(kInterfaces, choice.link));
    return NicSetupVerdict::Ready;
}

}
