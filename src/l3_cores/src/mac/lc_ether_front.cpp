// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/mac/lc_ether_front.h"

#include <array>
#include <cstddef>

#include "cores/mac/sonic_mailbox.h"
#include "infra/byte_count.h"
#include "svc/nic_slot_word.h"

namespace mister::cores::mac {

namespace {

constexpr std::array<std::byte, 4096> kZeros{};

}

void LcEtherFront::hide(svc::INicWindow& window) noexcept {
    window.store_slot(LcEtherWindow::kMagic, {});
}

void LcEtherFront::stage(const svc::NicCardSetup& setup, const svc::MacAddress& station) noexcept {
    TASTY_SEAT_BODY(LcEtherFront);
    stage_rom_(setup);
    window_.store_slot(LcEtherWindow::kMacProm, mac_prom(station));
}

void LcEtherFront::stage_rom_(const svc::NicCardSetup& setup) noexcept {
    for (std::size_t at = 0; at < LcEtherWindow::kRomWindow.size(); at += kZeros.size())
        window_.copy_in(LcEtherWindow::kRom + infra::ByteCount{at}, kZeros);
    window_.copy_in(
        LcEtherWindow::kRom + (LcEtherWindow::kRomWindow - setup.rom_bytes),
        setup.declaration_rom()
    );
}

void LcEtherFront::publish(SonicChip& chip) noexcept {
    TASTY_SEAT_BODY(LcEtherFront);
    store_shadows(window_, LcEtherWindow::kShadows, chip.shadows());
    window_.store_slot(LcEtherWindow::kInterrupt, svc::NicSlotWord{chip.int_line() ? 1u : 0u});
}

void LcEtherFront::show() noexcept {
    TASTY_SEAT_BODY(LcEtherFront);
    window_.store_slot(LcEtherWindow::kGeometry, LcEtherWindow::kLayout);
    window_.store_slot(LcEtherWindow::kMagic, LcEtherWindow::kAlive);
}

}
