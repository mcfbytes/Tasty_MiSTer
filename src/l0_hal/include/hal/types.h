// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <span>

#include "hal/reg_field.h"
#include "infra/affine.h"
#include "infra/decimal_text.h"
#include "infra/endian.h"
#include "infra/hex_text.h"
#include "infra/json_out.h"
#include "infra/prelude.h"
#include "os/map_length.h"
#include "os/screen_types.h"
#include "os/types.h"

namespace mister::os {
struct MapLength;
}

namespace mister::hal {

namespace ocram {
class RecordHeader;
}

namespace reg {
class Block;
class Lend;
}
template <class Layout>
class BlockView;
class ReachLend;

using ::mister::infra::affine::operator+;
using ::mister::infra::affine::operator-;
using ::mister::infra::affine::operator*;
using ::mister::infra::affine::operator/;
using ::mister::infra::affine::operator+=;
using ::mister::infra::affine::operator-=;

struct LinkWord {
    std::uint16_t v = 0;

    [[nodiscard]] constexpr LinkWord with_high_byte(std::uint8_t byte) const noexcept {
        return LinkWord{static_cast<std::uint16_t>(
            v | (static_cast<std::uint16_t>(byte) << std::numeric_limits<std::uint8_t>::digits)
        )};
    }

    [[nodiscard]] constexpr LinkWord with_high_byte_of(LinkWord low) const noexcept {
        return with_high_byte(low.low_byte());
    }

    [[nodiscard]] constexpr std::uint8_t low_byte() const noexcept {
        return static_cast<std::uint8_t>(v);
    }

    [[nodiscard]] constexpr std::byte low_lane() const noexcept { return std::byte{low_byte()}; }

    [[nodiscard]] static constexpr LinkWord of_byte(std::byte b) noexcept {
        return LinkWord{std::to_integer<std::uint16_t>(b)};
    }

    [[nodiscard]] constexpr std::uint8_t high_byte() const noexcept {
        constexpr unsigned kHighByteShift = std::numeric_limits<std::uint8_t>::digits;
        return static_cast<std::uint8_t>(v >> kHighByteShift);
    }

    [[nodiscard]] constexpr bool intersects(LinkWord mask) const noexcept {
        return (v & mask.v) != 0u;
    }

    [[nodiscard]] constexpr bool contains(LinkWord mask) const noexcept {
        return (v & mask.v) == mask.v;
    }

    [[nodiscard]] constexpr LinkWord masked(LinkWord mask) const noexcept {
        return LinkWord{static_cast<std::uint16_t>(v & mask.v)};
    }

    [[nodiscard]] constexpr LinkWord with(LinkWord bits) const noexcept {
        return LinkWord{static_cast<std::uint16_t>(v | bits.v)};
    }

    [[nodiscard]] constexpr LinkWord without(LinkWord bits) const noexcept {
        return LinkWord{static_cast<std::uint16_t>(v & ~bits.v)};
    }

    [[nodiscard]] static constexpr LinkWord all_ones() noexcept {
        return LinkWord{std::numeric_limits<std::uint16_t>::max()};
    }

    [[nodiscard]] static constexpr LinkWord load_le(std::span<const std::uint8_t, 2> b) noexcept {
        return LinkWord{infra::load_le<std::uint16_t>(b)};
    }

    [[nodiscard]] static constexpr LinkWord load_le(std::span<const std::byte, 2> b) noexcept {
        return LinkWord{infra::load_le<std::uint16_t>(b)};
    }

    template <os::ScreenMeasure M>
    [[nodiscard]] static constexpr LinkWord low_half_of(M measure) noexcept {
        return from_half(measure.v, 0);
    }

    template <class Decode>
    [[nodiscard]] constexpr decltype(auto) decoded(Decode&& decode) const noexcept {
        return decode(v);
    }

    [[nodiscard]] constexpr std::uint16_t bits() const noexcept { return v; }

    constexpr void store_le(std::span<std::uint8_t, 2> dst) const noexcept {
        infra::store_le<std::uint16_t>(dst, v);
    }

    constexpr void store_le(std::span<std::byte, 2> dst) const noexcept {
        infra::store_le<std::uint16_t>(dst, v);
    }

    constexpr void store_low(std::span<std::uint8_t, 1> dst) const noexcept { dst[0] = low_byte(); }

    constexpr void store_low(std::span<std::byte, 1> dst) const noexcept {
        dst[0] = std::byte{low_byte()};
    }

    [[nodiscard]] infra::HexText padded_hex() const noexcept {
        return infra::HexText::zero_padded(v);
    }

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    [[nodiscard]] constexpr Error refusal(Errc why, infra::ErrorSite at) const noexcept {
        return Error{why, at, v};
    }

    friend constexpr bool operator==(LinkWord, LinkWord) = default;

private:
    friend struct LinkHalves;
    friend class ocram::RecordHeader;
    template <std::size_t N>
    friend struct LinkWords;

    [[nodiscard]] static constexpr LinkWord from_half(
        std::uint64_t dword,
        std::size_t shift
    ) noexcept {
        return LinkWord{static_cast<std::uint16_t>(dword >> shift)};
    }

    [[nodiscard]] static constexpr std::uint32_t joined(LinkWord low, LinkWord high) noexcept {
        constexpr unsigned kHalfBits = std::numeric_limits<std::uint16_t>::digits;
        return static_cast<std::uint32_t>(low.v)
            | (static_cast<std::uint32_t>(high.v) << kHalfBits);
    }
};

static_assert(sizeof(LinkWord) == 2);

struct ButtonMask {
    std::uint16_t v = 0;

    [[nodiscard]] constexpr bool intersects(ButtonMask bits) const noexcept {
        return (v & bits.v) != 0u;
    }

    [[nodiscard]] constexpr ButtonMask with(ButtonMask bits) const noexcept {
        return ButtonMask{static_cast<std::uint16_t>(v | bits.v)};
    }

    friend constexpr bool operator==(ButtonMask, ButtonMask) = default;
};

using GpiField = RegField<std::uint32_t>;

inline constexpr GpiField kGpiDataField{0, 0x0000'FFFFu};
inline constexpr GpiField kGpiButtonsField{29, 0x3};

struct GpiWord {
    std::uint32_t v = 0;

    [[nodiscard]] constexpr std::uint32_t field(GpiField f) const noexcept { return f.get(v); }

    [[nodiscard]] constexpr bool test(GpiField f) const noexcept { return f.test(v); }

    [[nodiscard]] constexpr LinkWord data() const noexcept {
        return LinkWord{static_cast<std::uint16_t>(field(kGpiDataField))};
    }

    [[nodiscard]] constexpr ButtonMask buttons() const noexcept {
        return ButtonMask{static_cast<std::uint16_t>(field(kGpiButtonsField))};
    }

    [[nodiscard]] constexpr Error refusal(Errc why, infra::ErrorSite at) const noexcept {
        return Error{why, at, v};
    }

    friend constexpr bool operator==(GpiWord, GpiWord) = default;
};

struct ResetCounts;

struct EventCount8 {
    std::uint8_t v = 0;

    friend constexpr void json_field(
        infra::JsonOut& o,
        infra::JsonName key,
        EventCount8 c
    ) noexcept {
        o.field(key, c.v);
    }

    friend constexpr bool operator==(EventCount8, EventCount8) = default;

private:
    [[nodiscard]] static constexpr EventCount8 of_lane(
        RegField<std::uint32_t>::Value lane
    ) noexcept {
        return EventCount8{static_cast<std::uint8_t>(lane.v)};
    }
    friend struct SectorBlock;
    friend struct ResetCounts;
};

static_assert(sizeof(GpiWord) == 4);

struct LwOffset;
struct RegWord;

struct LwExtent {
    std::uint32_t v = 0;

    [[nodiscard]] static constexpr LwExtent of(RegWord w) noexcept;

    [[nodiscard]] static std::optional<LwExtent> of_length(os::MapLength len) noexcept;

    template <class Layout>
    [[nodiscard]] static constexpr LwExtent of_layout() noexcept {
        static_assert(Layout::kSize <= 0xFFFFFFFFull, "a layout larger than the 32-bit LW space");
        return LwExtent{static_cast<std::uint32_t>(Layout::kSize)};
    }

    [[nodiscard]] os::MapLength map_length() const noexcept;

    [[nodiscard]] constexpr bool covers(LwExtent want) const noexcept { return v >= want.v; }

    [[nodiscard]] constexpr LwExtent times(std::uint32_t n) const noexcept {
        return LwExtent{v * n};
    }

    [[nodiscard]] constexpr bool contains(LwOffset rel) const noexcept;

    [[nodiscard]] constexpr LwOffset from_origin() const noexcept;

    [[nodiscard]] constexpr Error refusal(Errc why, infra::ErrorSite at) const noexcept {
        return Error{why, at, v};
    }

    friend constexpr bool operator==(LwExtent, LwExtent) = default;
    friend constexpr auto operator<=>(LwExtent, LwExtent) = default;
};

struct LwOffset {
    static constexpr std::uint32_t kDword = 4;

    std::uint32_t v = 0;

    [[nodiscard]] static constexpr LwOffset of(RegWord w) noexcept;

    [[nodiscard]] constexpr LwOffset plus(LwOffset rel) const noexcept {
        return LwOffset{v + rel.v};
    }

    [[nodiscard]] constexpr bool dword_aligned() const noexcept {
        return (v & (kDword - 1u)) == 0u;
    }

    [[nodiscard]] constexpr bool fits(LwExtent window, LwExtent want) const noexcept {
        return want.v != 0 && want.v <= window.v && v <= window.v - want.v;
    }

    [[nodiscard]] constexpr LwExtent lead() const noexcept { return LwExtent{v}; }

    template <class Layout>
    [[nodiscard]] constexpr typename Layout::Reg reg_in() const noexcept {
        return static_cast<typename Layout::Reg>(v);
    }

    [[nodiscard]] constexpr std::size_t dword_index() const noexcept { return v / kDword; }

    [[nodiscard]] constexpr std::uint32_t distance_to(LwOffset from) const noexcept {
        return v - from.v;
    }

    template <class Layout>
    [[nodiscard]] std::optional<BlockView<Layout>> view_in(const reg::Block& lease) const noexcept;

    [[nodiscard]] constexpr os::MapLength byte_offset() const noexcept { return os::MapLength{v}; }

    [[nodiscard]] constexpr LwOffset relative_to(LwOffset origin) const noexcept {
        return LwOffset{v - origin.v};
    }

    [[nodiscard]] constexpr os::PhysAddr address_in(os::PhysAddr bridge) const noexcept {
        return bridge.advanced(v);
    }

    [[nodiscard]] constexpr infra::DecimalText text() const noexcept {
        return infra::DecimalText{v};
    }

    [[nodiscard]] constexpr Error refusal(Errc why, infra::ErrorSite at) const noexcept {
        return Error{why, at, v};
    }

    friend constexpr bool operator==(LwOffset, LwOffset) = default;
    friend constexpr auto operator<=>(LwOffset, LwOffset) = default;
};

constexpr bool LwExtent::contains(LwOffset rel) const noexcept {
    return rel.v < v;
}

constexpr LwOffset LwExtent::from_origin() const noexcept {
    return LwOffset{v};
}

struct FpgaAperture;
struct LinkHalves;

struct FabricBytes {
    std::uint32_t v = 0;
    using affine_count = FabricBytes;

    [[nodiscard]] static constexpr std::optional<FabricBytes> of(os::MapLength n) noexcept {
        if (n.bytes() > std::numeric_limits<std::uint32_t>::max())
            return std::nullopt;
        return FabricBytes{static_cast<std::uint32_t>(n.bytes())};
    }

    [[nodiscard]] static constexpr std::optional<FabricBytes> of(os::FileSize n) noexcept {
        if (n.v > std::numeric_limits<std::uint32_t>::max())
            return std::nullopt;
        return FabricBytes{static_cast<std::uint32_t>(n.v)};
    }

    [[nodiscard]] static constexpr FabricBytes of(RegWord w) noexcept;

    [[nodiscard]] constexpr os::PhysAddr past(os::PhysAddr base) const noexcept {
        return base.advanced(v);
    }

    [[nodiscard]] constexpr os::FileSize file_size() const noexcept { return os::FileSize{v}; }

    friend constexpr bool operator==(FabricBytes, FabricBytes) = default;
    friend constexpr auto operator<=>(FabricBytes, FabricBytes) = default;
};

struct FabricAddr {
    std::uint32_t v = 0;
    using affine_count = FabricBytes;

    [[nodiscard]] static constexpr FabricAddr of(RegWord w) noexcept;

    [[nodiscard]] constexpr bool dword_aligned() const noexcept {
        return (v & (LwOffset::kDword - 1u)) == 0u;
    }

    [[nodiscard]] infra::HexText padded_hex() const noexcept {
        return infra::HexText::zero_padded(v);
    }

    [[nodiscard]] constexpr std::optional<os::PhysAddr> physical_in(
        const FpgaAperture& aperture
    ) const noexcept;

    [[nodiscard]] constexpr FabricAddr advanced(std::uint32_t bytes) const noexcept {
        return FabricAddr{v + bytes};
    }

    [[nodiscard]] constexpr std::optional<FabricAddr> checked_advanced(
        FabricBytes n
    ) const noexcept {
        if (n > headroom())
            return std::nullopt;
        return *this + n;
    }

    [[nodiscard]] constexpr FabricBytes headroom() const noexcept {
        return FabricBytes{std::numeric_limits<std::uint32_t>::max() - v};
    }

    [[nodiscard]] constexpr LinkHalves halves() const noexcept;

    [[nodiscard]] constexpr os::PhysAddr folded_into(
        os::PhysAddr base,
        std::uint32_t mask
    ) const noexcept {
        return base.folded(v, mask);
    }

    [[nodiscard]] constexpr Error refusal(Errc why, infra::ErrorSite at) const noexcept {
        return Error{why, at, v};
    }

    friend constexpr bool operator==(FabricAddr, FabricAddr) = default;
    friend constexpr auto operator<=>(FabricAddr, FabricAddr) = default;
};

struct CoreTypeByte {
    static constexpr std::uint8_t kDualSdram = 0xA8;

    std::uint8_t v = 0;

    [[nodiscard]] constexpr bool dual_sdram() const noexcept { return v == kDualSdram; }

    friend constexpr bool operator==(CoreTypeByte, CoreTypeByte) = default;
};

static_assert(sizeof(CoreTypeByte) == 1);

inline constexpr CoreTypeByte kUnnegotiatedType{0x55};

enum class Width : std::uint8_t { Byte = 0, Word = 1 };

[[nodiscard]] constexpr std::size_t word_bytes(Width w) noexcept {
    return w == Width::Word ? sizeof(LinkWord::v) : 1u;
}

[[nodiscard]] constexpr std::size_t words(Width w, std::size_t bytes) noexcept {
    return w == Width::Word ? infra::affine::div_ceil(bytes, 2u) : bytes;
}

using SchedPolicy = os::SchedPolicy;

struct WordOffset {
    static constexpr std::size_t kWordBytes = 4;

    std::size_t v = 0;

    [[nodiscard]] constexpr bool fits_in(std::size_t region_bytes) const noexcept {
        return region_bytes >= kWordBytes && v <= (region_bytes - kWordBytes) / kWordBytes;
    }

    [[nodiscard]] constexpr os::MapLength byte_offset() const noexcept {
        return os::MapLength{v * kWordBytes};
    }

    [[nodiscard]] constexpr Error refusal(Errc code, infra::ErrorSite at) const noexcept {
        return Error{code, at, static_cast<std::uint32_t>(v)};
    }

    friend constexpr bool operator==(WordOffset, WordOffset) = default;
    friend constexpr auto operator<=>(WordOffset, WordOffset) = default;
};

struct HalfwordOffset {
    static constexpr std::size_t kHalfwordBytes = 2;

    std::size_t v = 0;

    [[nodiscard]] constexpr bool fits_in(std::size_t region_bytes) const noexcept {
        return region_bytes >= kHalfwordBytes
            && v <= (region_bytes - kHalfwordBytes) / kHalfwordBytes;
    }

    [[nodiscard]] constexpr os::MapLength byte_offset() const noexcept {
        return os::MapLength{v * kHalfwordBytes};
    }

    [[nodiscard]] constexpr Error refusal(Errc code, infra::ErrorSite at) const noexcept {
        return Error{code, at, static_cast<std::uint32_t>(v)};
    }

    friend constexpr bool operator==(HalfwordOffset, HalfwordOffset) = default;
    friend constexpr auto operator<=>(HalfwordOffset, HalfwordOffset) = default;
};

struct IoVersion {
    std::uint8_t v = 0;
    friend constexpr bool operator==(IoVersion, IoVersion) = default;
};

struct HeaderCtr {
    static constexpr std::uint8_t kMask = 0x7;

    struct Lag {
        std::uint8_t v = 0;

        [[nodiscard]] constexpr bool in_range(Lag lo, Lag hi) const noexcept {
            return v >= lo.v && v <= hi.v;
        }

        [[nodiscard]] constexpr bool at_least(Lag n) const noexcept { return v >= n.v; }

        [[nodiscard]] static constexpr Lag of_frames(std::uint32_t n) noexcept {
            return Lag{static_cast<std::uint8_t>(n & kMask)};
        }

        friend constexpr bool operator==(Lag, Lag) = default;
        friend constexpr auto operator<=>(Lag, Lag) = default;
    };

    static constexpr Lag kReach = Lag{kMask};

    std::uint8_t v = 0;

    [[nodiscard]] constexpr Lag lead_over(HeaderCtr older) const noexcept {
        return Lag{static_cast<std::uint8_t>((v - older.v) & kMask)};
    }

    [[nodiscard]] constexpr HeaderCtr plus(Lag n) const noexcept {
        return HeaderCtr{static_cast<std::uint8_t>((static_cast<std::uint32_t>(v) + n.v) & kMask)};
    }

    [[nodiscard]] constexpr HeaderCtr minus(Lag n) const noexcept {
        return HeaderCtr{static_cast<std::uint8_t>((static_cast<std::uint32_t>(v) - n.v) & kMask)};
    }

    [[nodiscard]] constexpr bool parity() const noexcept { return (v & 1u) != 0u; }

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    friend constexpr bool operator==(HeaderCtr, HeaderCtr) = default;
};

static_assert(sizeof(HeaderCtr) == 1);

struct BufNo {
    std::uint8_t v = 0;

    template <std::integral I>
    [[nodiscard]] static constexpr BufNo of(I i) noexcept {
        return BufNo{static_cast<std::uint8_t>(i)};
    }

    friend constexpr bool operator==(BufNo, BufNo) = default;
    friend constexpr auto operator<=>(BufNo, BufNo) = default;
};

struct TickRate;

struct TickSpan {
    std::uint32_t v = 0;

    [[nodiscard]] constexpr TickRate rate_over(std::chrono::nanoseconds elapsed) const noexcept;

    [[nodiscard]] constexpr Error refusal(Errc why, infra::ErrorSite at) const noexcept {
        return Error{why, at, v};
    }
};

struct Permille {
    std::uint32_t v = 0;
};

struct TickRate {
    std::uint64_t v = 0;

    [[nodiscard]] constexpr bool within(Permille tol, TickRate nominal) const noexcept {
        constexpr std::uint64_t kPerMille = 1000u;
        const std::uint64_t slack = nominal.v * tol.v / kPerMille;
        const std::uint64_t lo = nominal.v > slack ? nominal.v - slack : 0u;
        return v >= lo && v <= nominal.v + slack;
    }
};

constexpr TickRate TickSpan::rate_over(std::chrono::nanoseconds elapsed) const noexcept {
    constexpr std::uint64_t kNsPerSecond = 1'000'000'000u;
    return TickRate{std::uint64_t{v} * kNsPerSecond / static_cast<std::uint64_t>(elapsed.count())};
}

}
