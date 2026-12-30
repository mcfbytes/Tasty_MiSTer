// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>
#include <type_traits>

#include "infra/byte_count.h"
#include "infra/fixed_str.h"
#include "infra/seat.h"
#include "infra/span_cut.h"
#include "infra/xthread/telemetry.h"
#include "svc/nic_mac.h"

namespace mister::svc {

enum class GuestAddressBits : std::uint8_t { Bits24, Bits32 };

struct NicCardSetup {
    TASTY_SEAT_EXEMPT(const_shared);

    static constexpr std::size_t kRomMax = 32u * 1024u;

    using Iface = infra::FixedStr<16, infra::StrFit::Reject>;

    Iface iface{};
    MacAddress station{};
    GuestAddressBits addresses = GuestAddressBits::Bits24;
    infra::ByteCount rom_bytes{};
    std::array<std::byte, kRomMax> rom{};

    [[nodiscard]] bool is_tap() const noexcept { return iface.view().starts_with("tap"); }

    [[nodiscard]] std::span<const std::byte> declaration_rom() const noexcept {
        return infra::affine::first(std::span<const std::byte>(rom), rom_bytes);
    }
};

static_assert(std::is_trivially_copyable_v<NicCardSetup>);

using NicCardSetupCell = infra::xthread::Telemetry<NicCardSetup, infra::SeatTag::Main>;

}
