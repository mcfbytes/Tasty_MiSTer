// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "cores/mac/quadra_ether_dma.h"
#include "cores/mac/quadra_ether_raise.h"
#include "cores/mac/quadra_ether_window.h"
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

class QuadraEtherFront {
    TASTY_SEAT_RESIDENT(Nic);

public:
    static constexpr SonicAcknowledge kAcknowledge = SonicAcknowledge::InFabric;

    QuadraEtherFront(svc::INicWindow& window, svc::INicPort& port, const os::IClock& clock) noexcept
        : window_(window),
          dma_(window, port, clock),
          raise_(window) {}

    QuadraEtherFront(const QuadraEtherFront&) = delete;
    QuadraEtherFront& operator=(const QuadraEtherFront&) = delete;

    [[nodiscard]] static bool complete(const svc::NicCardSetup&) noexcept { return true; }

    [[nodiscard]] static svc::MacAddress station(
        const svc::NicCardSetup& setup,
        svc::INicPort& port
    ) noexcept;

    static void hide(svc::INicWindow& window) noexcept;

    [[nodiscard]] ISonicBus& bus() noexcept { return dma_; }

    [[nodiscard]] SonicRing& ring() noexcept { return dma_.ring(); }

    void restart(const svc::NicCardSetup&) noexcept;
    void stage(const svc::NicCardSetup&, const svc::MacAddress& station) noexcept;

    void publish(SonicChip& chip) noexcept;

    void show() noexcept;

    [[nodiscard]] SonicWord heard(SonicChip& chip, const SonicCommand& command) noexcept;

    void machine_reset() noexcept;

    void begin_pass() noexcept {}

    [[nodiscard]] infra::Tally take_sent() noexcept { return dma_.take_sent(); }

private:
    svc::INicWindow& window_;
    QuadraEtherDma dma_;
    QuadraEtherRaise raise_;
};

}
