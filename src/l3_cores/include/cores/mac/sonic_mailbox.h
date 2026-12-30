// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>

#include "cores/mac/sonic_registers.h"
#include "infra/affine.h"
#include "infra/byte_count.h"
#include "infra/byte_offset.h"
#include "svc/nic_mac.h"
#include "svc/nic_slot_word.h"
#include "svc/nic_window.h"

namespace mister::cores::mac {

using ::mister::infra::affine::operator+;
using ::mister::infra::affine::operator-;

struct SonicPageSlot {
    std::size_t v = 0;
    friend constexpr bool operator==(SonicPageSlot, SonicPageSlot) = default;
};

[[nodiscard]] constexpr infra::ByteOffset mailbox_slot(
    infra::ByteOffset base,
    SonicPageSlot n
) noexcept {
    return base + infra::ByteCount{n.v * svc::NicSlotWord::kBytes};
}

void store_shadows(
    svc::INicWindow& window,
    infra::ByteOffset at,
    const SonicShadows& regs
) noexcept;

[[nodiscard]] svc::NicSlotWord mac_prom(const svc::MacAddress& station) noexcept;

}
