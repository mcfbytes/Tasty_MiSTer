// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>

#include "cores/mac/guest_address.h"
#include "cores/mac/sonic_bus.h"
#include "cores/mac/sonic_mailbox.h"
#include "cores/mac/sonic_quad.h"
#include "cores/mac/sonic_registers.h"
#include "cores/mac/sonic_ring.h"
#include "infra/byte_count.h"
#include "infra/byte_offset.h"
#include "svc/nic_slot_word.h"

namespace mister::cores::mac {

struct QuadraEtherWindow {

    static constexpr infra::ByteOffset kTransfer{0x0000};
    static constexpr infra::ByteCount kTransferBytes{0x4000};

    static constexpr infra::ByteOffset kMagic{0x4000};
    static constexpr infra::ByteOffset kWriteIndex{0x4008};
    static constexpr infra::ByteOffset kShadows{0x4010};
    static constexpr infra::ByteOffset kRaise{0x4090};
    static constexpr infra::ByteOffset kRaiseTaken{0x4098};
    static constexpr infra::ByteOffset kMacProm{0x40A0};
    static constexpr infra::ByteOffset kGeometry{0x40A8};
    static constexpr infra::ByteOffset kPointers{0x40B0};
    static constexpr infra::ByteOffset kDmaCommand{0x40B8};
    static constexpr infra::ByteOffset kDmaStatus{0x40C0};
    static constexpr infra::ByteOffset kOps{0x4100};
    static constexpr infra::ByteOffset kRing{0x4800};

    static constexpr std::size_t kMostOps = 8;
    static constexpr GuestAddress kRamTop{0x0800'0000};

    static constexpr svc::NicSlotWord kAlive{0x4D63513845544834ULL};
    static constexpr svc::NicSlotWord kLayout{4};

    static constexpr SonicRingPlace kRingPlace{
        .write_index = kWriteIndex,
        .pointers = kPointers,
        .entries = kRing,
        .kind = SonicRingPlace::Pointers::ReadAndApplied
    };
};

static_assert(
    mailbox_slot(QuadraEtherWindow::kShadows, SonicPageSlot{kSonicRegisters / SonicQuad::kWords})
    == QuadraEtherWindow::kRaise
);
static_assert(
    mailbox_slot(QuadraEtherWindow::kRing, SonicPageSlot{SonicRingIndex::kEntries})
    == infra::ByteOffset{0x5000}
);

}
