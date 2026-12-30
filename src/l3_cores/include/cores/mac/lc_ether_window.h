// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "cores/mac/sonic_ring.h"
#include "infra/byte_count.h"
#include "infra/byte_offset.h"
#include "svc/nic_slot_word.h"

namespace mister::cores::mac {

struct LcEtherWindow {

    static constexpr infra::ByteOffset kTransfer{0x00000};
    static constexpr infra::ByteOffset kRom{0x10000};
    static constexpr infra::ByteCount kRomWindow{0x10000};

    static constexpr infra::ByteOffset kMagic{0x20000};
    static constexpr infra::ByteOffset kWriteIndex{0x20008};
    static constexpr infra::ByteOffset kShadows{0x20010};
    static constexpr infra::ByteOffset kInterrupt{0x20090};
    static constexpr infra::ByteOffset kMacProm{0x20098};
    static constexpr infra::ByteOffset kGeometry{0x200A0};
    static constexpr infra::ByteOffset kReadIndex{0x200A8};
    static constexpr infra::ByteOffset kDmaCommand{0x200B0};
    static constexpr infra::ByteOffset kDmaStatus{0x200B8};
    static constexpr infra::ByteOffset kRing{0x20800};

    static constexpr svc::NicSlotWord kAlive{0x4D634C4345544832ULL};

    static constexpr svc::NicSlotWord kLayout{2};

    static constexpr SonicRingPlace kRingPlace{
        .write_index = kWriteIndex,
        .pointers = kReadIndex,
        .entries = kRing,
        .kind = SonicRingPlace::Pointers::Read
    };
};

}
