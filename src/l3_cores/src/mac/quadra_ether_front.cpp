// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/mac/quadra_ether_front.h"

#include <array>
#include <optional>
#include <span>
#include <string_view>

#include "cores/mac/sonic_mailbox.h"

namespace mister::cores::mac {

namespace {

constexpr std::array<std::string_view, 2> kLenders{"eth0", "wlan0"};

}

svc::MacAddress QuadraEtherFront::station(
    const svc::NicCardSetup& setup,
    svc::INicPort& port
) noexcept {

    if (!setup.is_tap()) {
        if (const auto own = port.iface_mac(setup.iface.view()))
            return own->under(setup.station.oui());
    }
    for (const std::string_view lender : kLenders) {
        if (const auto lent = port.iface_mac(lender))
            return lent->under(setup.station.oui());
    }
    return setup.station;
}

void QuadraEtherFront::hide(svc::INicWindow& window) noexcept {
    window.store_slot(QuadraEtherWindow::kMagic, {});
}

void QuadraEtherFront::restart(const svc::NicCardSetup&) noexcept {
    TASTY_SEAT_BODY(QuadraEtherFront);
    dma_.restart();
    raise_.restart();
}

void QuadraEtherFront::stage(const svc::NicCardSetup&, const svc::MacAddress& station) noexcept {
    TASTY_SEAT_BODY(QuadraEtherFront);
    window_.store_slot(QuadraEtherWindow::kMacProm, mac_prom(station));
}

void QuadraEtherFront::publish(SonicChip& chip) noexcept {
    TASTY_SEAT_BODY(QuadraEtherFront);
    dma_.flush();
    store_shadows(window_, QuadraEtherWindow::kShadows, chip.shadows());
    dma_.ring().publish();
    raise_.post(chip.take_raised(), dma_.ring().applied());
}

void QuadraEtherFront::show() noexcept {
    TASTY_SEAT_BODY(QuadraEtherFront);
    window_.store_slot(QuadraEtherWindow::kGeometry, QuadraEtherWindow::kLayout);
    window_.store_slot(QuadraEtherWindow::kMagic, QuadraEtherWindow::kAlive);
}

SonicWord QuadraEtherFront::heard(SonicChip& chip, const SonicCommand& command) noexcept {
    TASTY_SEAT_BODY(QuadraEtherFront);
    if (command.reg() != SonicReg::Isr)
        return command.data();
    return raise_.qualify(chip.take_raised(), command.data(), SonicRaiseSeq::of(command.seen()));
}

void QuadraEtherFront::machine_reset() noexcept {
    TASTY_SEAT_BODY(QuadraEtherFront);
    dma_.forget();
    raise_.restart();
}

}
