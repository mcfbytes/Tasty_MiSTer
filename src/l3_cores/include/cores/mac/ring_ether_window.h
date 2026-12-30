// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "cores/core_window_decl.h"
#include "cores/mac/ring_ether_count.h"
#include "infra/affine.h"
#include "infra/byte_count.h"
#include "infra/byte_offset.h"
#include "svc/nic_mac.h"
#include "svc/nic_slot_word.h"

namespace mister::cores::mac {

using ::mister::infra::affine::operator+;

inline constexpr auto kRingEtherWindows = std::to_array<CoreWindowDecl>(
    {{.region = {0x1040'0000u, 0x0000'9000u, "mac-nic-ring"}}}
);

struct RingEtherEpoch {
    std::uint8_t v = 0;
    friend constexpr bool operator==(RingEtherEpoch, RingEtherEpoch) = default;
};

struct RingEtherMagic {
    static constexpr std::uint32_t kSignature = 0x50504345u;

    svc::NicSlotWord word{};

    [[nodiscard]] constexpr bool alive() const noexcept { return (word.v >> 32) == kSignature; }

    [[nodiscard]] constexpr RingEtherEpoch epoch() const noexcept {
        return RingEtherEpoch{static_cast<std::uint8_t>(word.v)};
    }
};

struct RingEtherWindow {
    static constexpr infra::ByteOffset kMagic{0x0000};
    static constexpr infra::ByteOffset kTxWritten{0x0008};
    static constexpr infra::ByteOffset kTxRead{0x0010};
    static constexpr infra::ByteOffset kRxWritten{0x0018};
    static constexpr infra::ByteOffset kRxRead{0x0020};
    static constexpr infra::ByteOffset kStation{0x0028};
    static constexpr infra::ByteOffset kTx{0x1000};
    static constexpr infra::ByteOffset kRx{0x5000};

    static constexpr infra::ByteCount kSlot{0x800};
    static constexpr infra::ByteCount kPayload{8};
    static constexpr infra::ByteCount kFrameMax{1536};

    [[nodiscard]] static constexpr infra::ByteOffset slot(
        infra::ByteOffset base,
        RingEtherCount n
    ) noexcept {
        return base + n.slot_lead(kSlot);
    }

    [[nodiscard]] static constexpr infra::ByteCount length(svc::NicSlotWord w) noexcept {
        return infra::ByteCount{static_cast<std::uint32_t>(w.v)};
    }

    [[nodiscard]] static constexpr svc::NicSlotWord length_word(infra::ByteCount n) noexcept {
        return svc::NicSlotWord{n.size()};
    }

    [[nodiscard]] static constexpr bool carries(infra::ByteCount n) noexcept {
        return n != infra::ByteCount{} && n <= kFrameMax;
    }

    [[nodiscard]] static svc::NicSlotWord station(const svc::MacAddress& host) noexcept {
        constexpr svc::MacAddress::Oui kOui{std::byte{0x08}, std::byte{0x00}, std::byte{0x07}};
        std::array<std::byte, svc::NicSlotWord::kBytes> b{};
        host.under(kOui).write(b);
        b[7] = std::byte{0x80};
        return svc::NicSlotWord::load(b);
    }
};

static_assert(
    RingEtherWindow::kRx.bytes() + RingEtherCount::kSlots * RingEtherWindow::kSlot.size()
    == kRingEtherWindows[0].region.len
);

}
