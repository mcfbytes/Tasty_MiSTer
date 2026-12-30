// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "cores/mac/lc_ether_dma.h"
#include "cores/mac/lc_ether_window.h"
#include "cores/mac/sonic_bus.h"
#include "cores/mac/sonic_chip.h"
#include "cores/mac/sonic_command.h"
#include "cores/mac/sonic_ring.h"
#include "cores/mac/sonic_word.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "svc/nic_card_setup.h"
#include "svc/nic_mac.h"
#include "svc/nic_port.h"
#include "svc/nic_window.h"

namespace mister::cores::mac {

class LcEtherFront {
    TASTY_SEAT_RESIDENT(Nic);

public:
    static constexpr SonicAcknowledge kAcknowledge = SonicAcknowledge::Shown;

    LcEtherFront(svc::INicWindow& window, svc::INicPort& port, const os::IClock& clock) noexcept
        : window_(window),
          dma_(window, port, clock) {}

    LcEtherFront(const LcEtherFront&) = delete;
    LcEtherFront& operator=(const LcEtherFront&) = delete;

    [[nodiscard]] static bool complete(const svc::NicCardSetup& setup) noexcept {
        return !setup.declaration_rom().empty();
    }

    [[nodiscard]] static svc::MacAddress station(
        const svc::NicCardSetup& setup,
        svc::INicPort&
    ) noexcept {
        return setup.station;
    }

    static void hide(svc::INicWindow& window) noexcept;

    [[nodiscard]] ISonicBus& bus() noexcept { return dma_; }

    [[nodiscard]] SonicRing& ring() noexcept { return dma_.ring(); }

    void restart(const svc::NicCardSetup& setup) noexcept { dma_.restart(setup.addresses); }

    void stage(const svc::NicCardSetup& setup, const svc::MacAddress& station) noexcept;

    void publish(SonicChip& chip) noexcept;

    void show() noexcept;

    [[nodiscard]] SonicWord heard(SonicChip&, const SonicCommand& command) noexcept {
        return command.data();
    }

    void machine_reset() noexcept {}

    void begin_pass() noexcept { dma_.begin_pass(); }

    [[nodiscard]] infra::Tally take_sent() noexcept { return dma_.take_sent(); }

private:
    void stage_rom_(const svc::NicCardSetup& setup) noexcept;

    svc::INicWindow& window_;
    LcEtherDma dma_;
};

}
