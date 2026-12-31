// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <compare>
#include <concepts>
#include <cstdint>
#include <cstddef>
#include <limits>
#include <ranges>
#include <tuple>
#include <optional>
#include <span>
#include <type_traits>

#include "infra/decimal_text.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/affine.h"
#include "infra/prelude.h"
#include "infra/span_cut.h"
#include "infra/endian.h"
#include "hal/types.h"
#include "os/types.h"
#include "proto/types.h"

namespace mister::svc {
struct Msf;
}

namespace mister::hal {
struct LinkHalves;
}

namespace mister::cores {

using ::mister::infra::affine::operator+;
using ::mister::infra::affine::operator-;
using ::mister::infra::affine::operator*;
using ::mister::infra::affine::operator/;
using ::mister::infra::affine::operator+=;
using ::mister::infra::affine::operator-=;

using proto::FileSize;
using proto::IoIndex;
using proto::PathId;
using proto::WideIoIndex;

struct CoreTypeMask {
    std::uint8_t v = 0;
    friend constexpr bool operator==(CoreTypeMask, CoreTypeMask) = default;
};

inline constexpr CoreTypeMask kAnyDialect{0xFF};

[[nodiscard]] constexpr bool applies(CoreTypeMask row, CoreTypeMask dialect) noexcept {
    return (row.v & dialect.v) != 0u;
}

struct CoreWindowSlot {
    std::uint8_t v = 0;

    template <class Row>
    [[nodiscard]] constexpr infra::OptRef<const Row> in(std::span<const Row> table) const noexcept {
        if (v >= table.size())
            return {};
        return infra::OptRef<const Row>{table[v]};
    }

    friend constexpr bool operator==(CoreWindowSlot, CoreWindowSlot) = default;
};

struct WindowOffset {
    std::uint32_t v = 0;

    [[nodiscard]] constexpr std::optional<hal::FabricAddr> past(
        hal::FabricAddr window_base
    ) const noexcept {
        return window_base.checked_advanced(hal::FabricBytes{v});
    }

    [[nodiscard]] constexpr proto::FileSize from_base(proto::FileSize base) const noexcept {
        return base + proto::FileSize{v};
    }

    [[nodiscard]] constexpr Error refusal(Errc code, infra::ErrorSite site) const noexcept {
        return Error{code, site, v};
    }

    friend constexpr bool operator==(WindowOffset, WindowOffset) = default;
};

struct AcsiTarget {
    std::uint8_t v = 0;

    [[nodiscard]] constexpr proto::DiskUnit unit() const noexcept { return proto::DiskUnit{v}; }

    [[nodiscard]] static constexpr AcsiTarget of(proto::DiskUnit drive) noexcept {
        return AcsiTarget{drive.v};
    }

    [[nodiscard]] constexpr Error refusal(Errc code, infra::ErrorSite site) const noexcept {
        return Error{code, site, v};
    }

    friend constexpr bool operator==(AcsiTarget, AcsiTarget) = default;
    friend constexpr auto operator<=>(AcsiTarget, AcsiTarget) = default;
};

struct ConfigSlot {
    std::uint8_t v = 0;

    [[nodiscard]] constexpr bool within(ConfigSlot limit) const noexcept { return v < limit.v; }

    [[nodiscard]] constexpr char digit() const noexcept { return static_cast<char>('0' + v); }

    friend constexpr bool operator==(ConfigSlot, ConfigSlot) = default;
};

inline constexpr ConfigSlot kStartupSlot{0};

struct WordId {
    std::uint8_t v = 0;
    friend constexpr bool operator==(WordId, WordId) = default;
};

struct ChoiceCount {
    std::uint8_t v = 0;
    inline static constexpr std::uint8_t kAll = 0;

    [[nodiscard]] static constexpr ChoiceCount all() noexcept { return ChoiceCount{kAll}; }

    [[nodiscard]] constexpr bool is_all() const noexcept { return v == kAll; }

    [[nodiscard]] constexpr proto::FieldCount reach(proto::FieldCount declared) const noexcept {
        return is_all() ? declared : proto::FieldCount{v};
    }

    friend constexpr bool operator==(ChoiceCount, ChoiceCount) = default;
    friend constexpr auto operator<=>(ChoiceCount, ChoiceCount) = default;
};

struct OptionTag {
    std::uint8_t v = 0;

    [[nodiscard]] constexpr std::uint8_t wire() const noexcept { return v; }

    [[nodiscard]] constexpr Error refusal(Errc code, infra::ErrorSite site) const noexcept {
        return Error{code, site, v};
    }

    friend constexpr bool operator==(OptionTag, OptionTag) = default;
    friend constexpr auto operator<=>(OptionTag, OptionTag) = default;
};

struct JoyBit {
    std::uint8_t v = 0;

    [[nodiscard]] constexpr proto::JoyMask mask() const noexcept { return proto::JoyMask{1u << v}; }

    [[nodiscard]] constexpr bool fits() const noexcept {
        return v < std::numeric_limits<std::uint32_t>::digits;
    }

    friend constexpr bool operator==(JoyBit, JoyBit) = default;
};

static_assert(
    std::is_same_v<decltype(proto::JoyMask::v), std::uint32_t>,
    "JoyBit::fits counts a uint32_t's bits"
);

struct BaudRate {
    std::uint32_t v = 0;

    [[nodiscard]] constexpr hal::LinkHalves halves() const noexcept;

    [[nodiscard]] constexpr infra::DecimalText text() const noexcept {
        return infra::DecimalText{v};
    }

    static constexpr std::size_t kCardBytes = sizeof(std::uint32_t);

    [[nodiscard]] static constexpr BaudRate from_le(
        std::span<const std::uint8_t, kCardBytes> word
    ) noexcept {
        return BaudRate{infra::load_le<std::uint32_t>(word)};
    }

    constexpr void store_le(std::span<std::uint8_t, kCardBytes> word) const noexcept {
        infra::store_le<std::uint32_t>(word, v);
    }

    friend constexpr bool operator==(BaudRate, BaudRate) = default;
    friend constexpr auto operator<=>(BaudRate, BaudRate) = default;
};

inline constexpr BaudRate kDefaultUartBaud{115200};

struct SaveRowCount;

struct SaveRow {
    std::uint8_t v = 0;
    using affine_count = SaveRowCount;
    using affine_index = SaveRow;

    [[nodiscard]] constexpr SaveRow next() const noexcept {
        return SaveRow{static_cast<std::uint8_t>(v + 1u)};
    }

    [[nodiscard]] constexpr Error refusal(Errc code, infra::ErrorSite site) const noexcept {
        return Error{code, site, v};
    }

    [[nodiscard]] constexpr proto::SlotIndex block_slot() const noexcept {
        return proto::SlotIndex{v};
    }

    friend constexpr bool operator==(SaveRow, SaveRow) = default;
};

struct SectorCount {
    std::int32_t v = 0;
    using affine_count = SectorCount;

    [[nodiscard]] static constexpr SectorCount of(proto::BlockCount n) noexcept {
        return SectorCount{static_cast<std::int32_t>(n.v)};
    }

    [[nodiscard]] constexpr SectorCount magnitude() const noexcept {
        return SectorCount{v < 0 ? -v : v};
    }

    [[nodiscard]] constexpr proto::FileSize bytes(proto::BlockSize frame_size) const noexcept {
        if (v < 0)
            return proto::FileSize{};
        return frame_size.bytes_of(proto::BlockCount{static_cast<std::uint32_t>(v)});
    }

    [[nodiscard]] constexpr std::uint32_t to_wire() const noexcept {
        return static_cast<std::uint32_t>(v);
    }

    [[nodiscard]] constexpr svc::Msf stock_msf() const noexcept;

    [[nodiscard]] constexpr svc::Msf wrapped_msf() const noexcept;
    friend constexpr bool operator==(SectorCount, SectorCount) = default;
    friend constexpr auto operator<=>(SectorCount, SectorCount) = default;
};

struct HeadLba {
    std::int32_t v = 0;
    using affine_count = SectorCount;

    [[nodiscard]] static constexpr HeadLba of(proto::Lba lba) noexcept {
        return HeadLba{static_cast<std::int32_t>(lba.v)};
    }

    [[nodiscard]] static constexpr HeadLba of(svc::Msf msf) noexcept;

    [[nodiscard]] constexpr std::optional<proto::Lba> readable() const noexcept {
        if (v < 0)
            return std::nullopt;
        return proto::Lba{static_cast<std::uint32_t>(v)};
    }

    constexpr void store_be24(std::span<std::uint8_t, 3> dst) const noexcept {
        constexpr unsigned kByteBits = 8;
        constexpr unsigned kTopShift = 2 * kByteBits;
        const std::uint32_t fad = static_cast<std::uint32_t>(v);
        dst.front() = static_cast<std::uint8_t>(fad >> kTopShift);
        dst[1] = static_cast<std::uint8_t>(fad >> kByteBits);
        dst.back() = static_cast<std::uint8_t>(fad);
    }

    template <class Row>
    [[nodiscard]] constexpr const Row& row_in(std::span<const Row> table) const noexcept {
        const std::int32_t rows = static_cast<std::int32_t>(table.size());
        const std::int32_t row = v % rows;
        return table[static_cast<std::size_t>(row < 0 ? row + rows : row)];
    }

    [[nodiscard]] constexpr svc::Msf msf() const noexcept;

    [[nodiscard]] constexpr svc::Msf stock_msf() const noexcept;

    [[nodiscard]] constexpr svc::Msf wrapped_msf() const noexcept;
    friend constexpr bool operator==(HeadLba, HeadLba) = default;
    friend constexpr auto operator<=>(HeadLba, HeadLba) = default;
};

struct HeadMove {
    HeadLba from{};
    HeadLba to{};

    [[nodiscard]] constexpr SectorCount distance() const noexcept { return to - from; }

    [[nodiscard]] constexpr bool is_backward() const noexcept { return to < from; }

    friend constexpr bool operator==(HeadMove, HeadMove) = default;
};

enum class DiscType : std::uint8_t { CdRom = 0x00, CdRomXa = 0x20 };

struct ReplayLead {
    std::int32_t v = 0;

    [[nodiscard]] constexpr std::int32_t frames() const noexcept { return v; }

    template <std::integral I>
    [[nodiscard]] constexpr bool fits_in() const noexcept {
        return v >= std::numeric_limits<I>::min() && v <= std::numeric_limits<I>::max();
    }

    [[nodiscard]] constexpr infra::DecimalText text() const noexcept {
        return infra::DecimalText{v};
    }

    friend constexpr bool operator==(ReplayLead, ReplayLead) = default;
    friend constexpr auto operator<=>(ReplayLead, ReplayLead) = default;
};

struct ClockHz {
    std::uint32_t v = 0;

    [[nodiscard]] constexpr bool valid() const noexcept { return v != 0; }

    friend constexpr bool operator==(ClockHz, ClockHz) = default;
};

struct CoreClocks {
    std::uint64_t v = 0;

    [[nodiscard]] constexpr bool zero() const noexcept { return v == 0; }

    [[nodiscard]] constexpr std::optional<std::chrono::nanoseconds> span(
        ClockHz hz
    ) const noexcept {
        if (!hz.valid())
            return std::nullopt;
        constexpr std::uint64_t kNsPerSecond = 1'000'000'000u;
        const std::uint64_t whole = v / hz.v;
        if (whole > std::numeric_limits<std::uint64_t>::max() / kNsPerSecond)
            return std::nullopt;
        const std::uint64_t whole_ns = whole * kNsPerSecond;
        const std::uint64_t part_ns = (v % hz.v) * kNsPerSecond / hz.v;
        const auto max_ns = static_cast<std::uint64_t>(std::chrono::nanoseconds::max().count());
        if (whole_ns > max_ns - part_ns)
            return std::nullopt;
        return std::chrono::nanoseconds{static_cast<std::int64_t>(whole_ns + part_ns)};
    }

    friend constexpr bool operator==(CoreClocks, CoreClocks) = default;
};

struct LateFrames {
    std::uint8_t v = 0;

    [[nodiscard]] constexpr std::uint8_t count() const noexcept { return v; }

    [[nodiscard]] constexpr bool any() const noexcept { return v != 0; }

    [[nodiscard]] constexpr auto slips() const noexcept {
        return std::views::iota(1u, static_cast<unsigned>(v) + 1u) | std::views::reverse;
    }

    friend constexpr bool operator==(LateFrames, LateFrames) = default;
};

}
