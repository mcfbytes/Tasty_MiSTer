// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <sched.h>

#include <algorithm>
#include <array>
#include <bit>
#include <compare>
#include <concepts>
#include <cstddef>
#include <cstdint>
#include <limits>
#include <optional>
#include <ranges>
#include <span>
#include <string_view>

#include "infra/affine.h"
#include "infra/byte_count.h"
#include "infra/decimal_text.h"
#include "infra/endian.h"
#include "infra/error.h"
#include "infra/hex_text.h"
#include "infra/index_set.h"
#include "infra/json_out.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/map_length.h"

namespace mister::os {

using ::mister::infra::affine::operator+;
using ::mister::infra::affine::operator-;
using ::mister::infra::affine::operator*;
using ::mister::infra::affine::operator/;
using ::mister::infra::affine::operator+=;
using ::mister::infra::affine::operator-=;

struct PageLead;

struct PhysAddr {
    std::uint64_t v = 0;

    [[nodiscard]] constexpr PhysAddr advanced(std::uint64_t bytes) const noexcept {
        return PhysAddr{v + bytes};
    }

    [[nodiscard]] constexpr std::uint64_t offset_from(PhysAddr base) const noexcept {
        return v - base.v;
    }

    [[nodiscard]] constexpr PhysAddr folded(
        std::uint32_t offset,
        std::uint32_t mask
    ) const noexcept {
        return PhysAddr{v | (offset & mask)};
    }

    [[nodiscard]] constexpr PageLead page_lead(std::size_t page_bytes) const noexcept;

    [[nodiscard]] constexpr std::optional<MapLength> past(PhysAddr base) const noexcept {
        if (v < base.v)
            return std::nullopt;
        return MapLength{static_cast<std::size_t>(v - base.v)};
    }

    [[nodiscard]] constexpr bool misaligned_to(std::size_t granule) const noexcept {
        return v % granule != 0;
    }

    [[nodiscard]] constexpr bool misaligned_to(infra::ByteCount granule) const noexcept {
        return !granule.divides(v);
    }

    [[nodiscard]] constexpr std::int64_t file_offset() const noexcept {
        return static_cast<std::int64_t>(v);
    }

    [[nodiscard]] constexpr Error refusal(Errc code, infra::ErrorSite site) const noexcept {
        return Error{code, site, static_cast<std::uint32_t>(v)};
    }

    friend constexpr bool operator==(PhysAddr, PhysAddr) = default;
    friend constexpr auto operator<=>(PhysAddr, PhysAddr) = default;
};

struct PageLead {
    PhysAddr page;
    std::size_t lead;
};

constexpr PageLead PhysAddr::page_lead(std::size_t page_bytes) const noexcept {
    const std::size_t lead = static_cast<std::size_t>(v) & (page_bytes - 1u);
    return PageLead{.page = PhysAddr{v - static_cast<std::uint32_t>(lead)}, .lead = lead};
}

[[nodiscard]] constexpr std::uint32_t low32(PhysAddr a) noexcept {
    return static_cast<std::uint32_t>(a.v);
}

struct VtNumber {
    std::uint16_t v = 0;

    [[nodiscard]] constexpr std::optional<std::string_view> tty_path(
        std::span<char> out
    ) const noexcept {
        constexpr std::string_view kPrefix{"/dev/tty"};
        const infra::DecimalText digits{v};
        const std::string_view number = digits.view();
        if (out.size() < kPrefix.size() + number.size() + 1)
            return std::nullopt;
        std::size_t i = 0;
        for (const char c : kPrefix)
            out[i++] = c;
        for (const char c : number)
            out[i++] = c;
        out[i] = '\0';
        return std::string_view{out.data(), i};
    }

    [[nodiscard]] bool activate_on(int console_fd) const noexcept;

    friend constexpr bool operator==(VtNumber, VtNumber) = default;
};

static_assert(sizeof(VtNumber) == 2);

struct FsMagic {
    std::uint32_t v = 0;
    friend constexpr bool operator==(FsMagic, FsMagic) = default;
};

static_assert(sizeof(FsMagic) == 4);

struct CpuSet {
    static constexpr unsigned kCpus = 64;
    std::uint64_t v = 0;

    [[nodiscard]] constexpr bool empty() const noexcept { return v == 0; }

    [[nodiscard]] constexpr CpuSet intersect(CpuSet other) const noexcept {
        return CpuSet{v & other.v};
    }

    [[nodiscard]] constexpr CpuSet without(CpuSet other) const noexcept {
        return CpuSet{v & ~other.v};
    }

    [[nodiscard]] infra::HexText text() const noexcept { return infra::HexText{v}; }

    friend constexpr bool operator==(CpuSet, CpuSet) = default;
};

static_assert(sizeof(CpuSet) == 8);

inline constexpr std::uint8_t kCpuMaskGroupBits = 32;

struct CpuId {
    std::uint8_t v = 0;

    [[nodiscard]] constexpr CpuSet as_set() const noexcept {
        return CpuSet{v < CpuSet::kCpus ? (std::uint64_t{1} << v) : 0u};
    }

    [[nodiscard]] constexpr CpuSet set_through() const noexcept {
        return CpuSet{
            v + 1u < CpuSet::kCpus ? (std::uint64_t{1} << (v + 1u)) - 1u : ~std::uint64_t{0}
        };
    }

    [[nodiscard]] constexpr CpuId next() const noexcept {
        return CpuId{static_cast<std::uint8_t>(v < kCpuMaskGroupBits ? v + 1 : kCpuMaskGroupBits)};
    }

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    [[nodiscard]] constexpr bool below(std::size_t online) const noexcept { return v < online; }

    [[nodiscard]] constexpr bool is_last_of(std::size_t online) const noexcept {
        return std::size_t{v} + 1 == online;
    }

    friend constexpr bool operator==(CpuId, CpuId) = default;
    friend constexpr auto operator<=>(CpuId, CpuId) = default;
};

static_assert(sizeof(CpuId) == 1);

#if CPU_SETSIZE > UINT8_MAX

static_assert(UINT8_MAX < CPU_SETSIZE, "a CpuId can never name a cpu past the libc cpu_set_t");

[[nodiscard]] inline cpu_set_t cpu_set_of(CpuId cpu) noexcept {
    cpu_set_t set;
    CPU_ZERO(&set);
    CPU_SET(cpu.v, &set);
    return set;
}

[[nodiscard]] inline bool cpu_set_has(const cpu_set_t& set, CpuId cpu) noexcept {
    return CPU_ISSET(cpu.v, &set) != 0;
}

[[nodiscard]] inline cpu_set_t cpu_set_through(CpuId last) noexcept {
    cpu_set_t set;
    CPU_ZERO(&set);
    for (unsigned c = 0; c <= last.v; ++c)
        CPU_SET(c, &set);
    return set;
}
#else

[[nodiscard]] inline cpu_set_t cpu_set_of(CpuId cpu) noexcept {
    cpu_set_t set;
    CPU_ZERO(&set);
    if (cpu.v < CPU_SETSIZE)
        CPU_SET(cpu.v, &set);
    return set;
}

[[nodiscard]] inline bool cpu_set_has(const cpu_set_t& set, CpuId cpu) noexcept {
    return cpu.v < CPU_SETSIZE && CPU_ISSET(cpu.v, &set) != 0;
}

[[nodiscard]] inline cpu_set_t cpu_set_through(CpuId last) noexcept {
    cpu_set_t set;
    CPU_ZERO(&set);
    for (unsigned c = 0; c <= last.v && c < CPU_SETSIZE; ++c)
        CPU_SET(c, &set);
    return set;
}
#endif

enum class SchedPolicy : std::uint8_t { Fifo, Other };

[[nodiscard]] constexpr SchedPolicy sched_policy_of(int policy) noexcept {
    return policy == SCHED_FIFO ? SchedPolicy::Fifo : SchedPolicy::Other;
}

[[nodiscard]] constexpr int sched_policy_field(SchedPolicy policy) noexcept {
    return policy == SchedPolicy::Fifo ? SCHED_FIFO : 0;
}

constexpr void json_field(infra::JsonOut& o, infra::JsonName key, SchedPolicy policy) noexcept {
    o.field(key, sched_policy_field(policy));
}

enum class UioLine : std::uint8_t {};

[[nodiscard]] constexpr std::uint32_t to_ordinal(UioLine line) noexcept {
    return static_cast<std::uint32_t>(line);
}

[[nodiscard]] constexpr UioLine pool_line_at(
    std::uint32_t ordinal,
    std::uint32_t first_line
) noexcept {
    return static_cast<UioLine>(ordinal - first_line);
}

struct F2hLine {
    std::uint32_t v = 0;

    [[nodiscard]] static constexpr F2hLine of_pool(UioLine index, F2hLine first) noexcept {
        return F2hLine{first.v + to_ordinal(index)};
    }

    [[nodiscard]] constexpr F2hLine next() const noexcept { return F2hLine{v + 1u}; }

    [[nodiscard]] constexpr infra::DecimalText text() const noexcept {
        return infra::DecimalText{v};
    }

    friend constexpr bool operator==(F2hLine, F2hLine) = default;
    friend constexpr auto operator<=>(F2hLine, F2hLine) = default;
};

struct F2hLineCount {
    std::uint32_t v = 0;

    [[nodiscard]] constexpr std::optional<F2hLine> last() const noexcept {
        if (v == 0u)
            return std::nullopt;
        return F2hLine{v - 1u};
    }

    friend constexpr bool operator==(F2hLineCount, F2hLineCount) = default;
};

static_assert(sizeof(F2hLineCount) == 4);

struct UioMinor {
    std::uint32_t v = 0;

    [[nodiscard]] constexpr infra::DecimalText text() const noexcept {
        return infra::DecimalText{v};
    }

    friend constexpr bool operator==(UioMinor, UioMinor) = default;
};

static_assert(sizeof(UioMinor) == 4);

struct KernelIrq {
    std::uint32_t v = 0;

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    friend constexpr bool operator==(KernelIrq, KernelIrq) = default;
};

struct CpuMask {
    std::uint32_t v = 0;

    [[nodiscard]] static constexpr CpuMask of(CpuId cpu) noexcept {
        return CpuMask{Bits{}.with_or_unchanged(cpu).v};
    }

    [[nodiscard]] static constexpr CpuMask below(CpuId cpu) noexcept {
        return CpuMask{cpu.v >= kCpuMaskGroupBits ? ~std::uint32_t{0} : ((1u << cpu.v) - 1u)};
    }

    [[nodiscard]] constexpr bool contains(CpuId cpu) const noexcept { return bits().contains(cpu); }

    [[nodiscard]] constexpr bool contains(CpuMask cpus) const noexcept {
        return bits().contains(Bits{cpus.v});
    }

    [[nodiscard]] constexpr bool empty() const noexcept { return bits().empty(); }

    [[nodiscard]] constexpr bool intersects(CpuMask other) const noexcept {
        return bits().intersects(Bits{other.v});
    }

    [[nodiscard]] constexpr CpuMask without(CpuMask drop) const noexcept {
        return CpuMask{bits().without(Bits{drop.v}).v};
    }

    [[nodiscard]] infra::HexText hex() const noexcept { return infra::HexText{v}; }

    friend constexpr bool operator==(CpuMask, CpuMask) = default;

private:
    using Bits = infra::IndexSet<CpuId, kCpuMaskGroupBits, std::uint32_t>;

    [[nodiscard]] constexpr Bits bits() const noexcept { return Bits{v}; }
};

struct I2cAddr {
    static constexpr std::uint8_t kOpWrite = 0x80;

    std::uint8_t v = 0;

    [[nodiscard]] constexpr std::uint8_t op_byte(bool write) const noexcept {
        return static_cast<std::uint8_t>(v | (write ? kOpWrite : 0u));
    }

    [[nodiscard]] bool claim_on(int fd) const noexcept;

    [[nodiscard]] constexpr Error refusal(Errc code, infra::ErrorSite at) const noexcept {
        return Error{code, at, std::uint32_t{v}};
    }

    friend constexpr bool operator==(I2cAddr, I2cAddr) = default;
};

struct I2cReg {
    std::uint8_t v = 0;

    template <std::integral I>
    [[nodiscard]] constexpr I2cReg plus(I n) const noexcept {
        return I2cReg{static_cast<std::uint8_t>(v + n)};
    }

    [[nodiscard]] constexpr std::uint32_t errno_detail(const Error& cause) const noexcept {
        return v | (cause.detail << kErrnoShift);
    }

    static constexpr unsigned kErrnoShift = 8;

    [[nodiscard]] static constexpr std::uint8_t command_of(std::optional<I2cReg> reg) noexcept {
        return reg ? reg->v : std::uint8_t{0};
    }

    friend constexpr bool operator==(I2cReg, I2cReg) = default;
};

struct ByteSize;
struct FileOffset;

struct FileSize {
    TASTY_SEAT_EXEMPT(const_shared);
    std::uint64_t v = 0;
    static constexpr std::size_t cut_element_bytes = 1;

    [[nodiscard]] static constexpr FileSize of(infra::ByteCount bytes) noexcept {
        return FileSize{static_cast<std::uint64_t>(bytes.v)};
    }

    [[nodiscard]] static constexpr FileSize of(ByteSize size) noexcept;

    template <class B>
        requires(sizeof(B) == sizeof(char))
    [[nodiscard]] static constexpr FileSize of(std::span<B> buf) noexcept {
        return FileSize{buf.size_bytes()};
    }

    template <class Buf>
        requires(sizeof(typename Buf::value_type) == sizeof(char))
    [[nodiscard]] Buf zeroed() const {
        return Buf(static_cast<std::size_t>(v), typename Buf::value_type{});
    }

    template <class Buf>
        requires(sizeof(typename Buf::value_type) == sizeof(char))
    void resize_in(Buf& buf) const {
        buf.resize(static_cast<std::size_t>(v));
    }

    template <class Buf>
        requires(sizeof(typename Buf::value_type) == sizeof(char))
    void reserve_in(Buf& buf) const {
        buf.reserve(static_cast<std::size_t>(v));
    }

    [[nodiscard]] constexpr std::int64_t seek_length() const noexcept {
        return static_cast<std::int64_t>(v);
    }

    [[nodiscard]] constexpr std::uint32_t low_word() const noexcept {
        return static_cast<std::uint32_t>(v);
    }

    [[nodiscard]] constexpr std::uint32_t high_word() const noexcept {
        return static_cast<std::uint32_t>(v >> std::numeric_limits<std::uint32_t>::digits);
    }

    constexpr void store_le32(std::span<std::byte, 4> dst) const noexcept {
        infra::store_le<std::uint32_t>(dst, low_word());
    }

    constexpr void store_be32(std::span<std::byte, 4> dst) const noexcept {
        infra::store_be<std::uint32_t>(dst, low_word());
    }

    [[nodiscard]] constexpr std::array<std::uint8_t, 3> csd_size_bytes() const noexcept {
        constexpr unsigned kCsdSizeShift0 = 9;
        constexpr unsigned kCsdSizeShift1 = 17;
        constexpr unsigned kCsdSizeShift2 = 25;
        return {
            static_cast<std::uint8_t>(v >> kCsdSizeShift0),
            static_cast<std::uint8_t>(v >> kCsdSizeShift1),
            static_cast<std::uint8_t>(v >> kCsdSizeShift2)
        };
    }

    [[nodiscard]] constexpr FileSize min(FileSize other) const noexcept {
        return FileSize{std::min(v, other.v)};
    }

    [[nodiscard]] constexpr FileSize advance(FileSize by) const noexcept { return *this + by; }

    [[nodiscard]] constexpr std::uint32_t detail() const noexcept { return low_word(); }

    [[nodiscard]] constexpr Error refusal(Errc code, infra::ErrorSite at) const noexcept {
        return Error{code, at, low_word()};
    }

    [[nodiscard]] constexpr bool within_tolerance_of(
        FileSize want,
        FileSize tolerance
    ) const noexcept {
        const std::uint64_t delta = v > want.v ? v - want.v : want.v - v;
        return delta <= tolerance.v;
    }

    template <std::integral Word>
    [[nodiscard]] constexpr Word file_word() const noexcept {
        constexpr unsigned kHalfBits = 32;
        return static_cast<Word>(static_cast<std::uint64_t>(high_word()) << kHalfBits | low_word());
    }

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    [[nodiscard]] constexpr bool misaligned_to(infra::ByteCount granule) const noexcept {
        return !granule.divides(v);
    }

    [[nodiscard]] infra::HexText hex() const noexcept { return infra::HexText{v}; }

    using affine_count = FileSize;

    [[nodiscard]] constexpr bool empty() const noexcept { return v == 0; }

    [[nodiscard]] constexpr bool within(FileSize lo, FileSize hi) const noexcept {
        return lo.v <= v && v <= hi.v;
    }

    [[nodiscard]] constexpr bool holds(FileOffset at) const noexcept;

    [[nodiscard]] constexpr std::size_t clamp_write(FileOffset at, std::size_t want) const noexcept;

    [[nodiscard]] constexpr FileSize after_header(FileSize header) const noexcept {
        return infra::affine::saturating_sub(*this, header);
    }

    [[nodiscard]] constexpr std::uint64_t whole_records(FileSize record) const noexcept {
        return v / record.v;
    }

    [[nodiscard]] constexpr FileSize bytes_past_whole(FileSize record) const noexcept {
        return FileSize{v % record.v};
    }

    friend constexpr bool operator==(FileSize, FileSize) = default;
    friend constexpr auto operator<=>(FileSize, FileSize) = default;
};

struct FileOffset {
    TASTY_SEAT_EXEMPT(const_shared);
    std::uint64_t v = 0;
    using affine_count = FileSize;
    static constexpr std::size_t cut_element_bytes = 1;

    [[nodiscard]] constexpr FileSize remaining_in(FileSize whole) const noexcept;

    [[nodiscard]] constexpr std::int64_t seek_offset() const noexcept {
        return static_cast<std::int64_t>(v);
    }

    [[nodiscard]] constexpr std::optional<FileOffset> seek_by(std::int64_t by) const noexcept {
        const std::int64_t at = static_cast<std::int64_t>(v) + by;
        if (at < 0)
            return std::nullopt;
        return FileOffset{static_cast<std::uint64_t>(at)};
    }

    [[nodiscard]] constexpr std::uint64_t seek_word() const noexcept { return v; }

    constexpr void stamp_into(std::uint64_t& word) const noexcept { word = seek_word(); }

    [[nodiscard]] constexpr Error refusal(Errc code, infra::ErrorSite at) const noexcept {
        return Error{code, at, static_cast<std::uint32_t>(v)};
    }

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    friend constexpr bool operator==(FileOffset, FileOffset) = default;
    friend constexpr auto operator<=>(FileOffset, FileOffset) = default;
};

inline constexpr FileOffset kFileStart{};
static_assert(infra::affine::Position<FileOffset>);
static_assert(kFileStart + FileSize{5} - kFileStart == FileSize{5});
static_assert(!kFileStart.seek_by(-1) && kFileStart.seek_by(7) == kFileStart + FileSize{7});

constexpr FileSize FileOffset::remaining_in(FileSize whole) const noexcept {
    return whole.after_header(*this - kFileStart);
}

constexpr bool FileSize::holds(FileOffset at) const noexcept {
    return at.v < v;
}

constexpr std::size_t FileSize::clamp_write(FileOffset at, std::size_t want) const noexcept {
    if (!holds(at))
        return 0;
    const std::uint64_t room = v - at.v;
    return static_cast<std::size_t>(std::min<std::uint64_t>(want, room));
}

static_assert((kFileStart + FileSize{5}).remaining_in(FileSize{3}) == FileSize{});

}
