// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <climits>
#include <compare>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "infra/byte_count.h"
#include "infra/byte_offset.h"
#include "infra/indexed_array.h"
#include "svc/six_and_two.h"
#include "svc/woz_format.h"

namespace mister::svc::woz {

inline constexpr std::byte kSyncByte{0xFF};

struct SyncRun {
    std::uint16_t v = 0;

    [[nodiscard]] static constexpr SyncRun filling(infra::ByteCount gap) noexcept {
        constexpr std::size_t kByteBits = CHAR_BIT;
        constexpr std::size_t kSyncBits = 10;
        return SyncRun{static_cast<std::uint16_t>(gap * kByteBits / infra::ByteCount{kSyncBits})};
    }

    [[nodiscard]] constexpr SyncRun next() const noexcept {
        return SyncRun{static_cast<std::uint16_t>(v + 1u)};
    }

    friend constexpr bool operator==(SyncRun, SyncRun) = default;
    friend constexpr auto operator<=>(SyncRun, SyncRun) = default;
};

class BitWriter {
public:
    explicit BitWriter(std::span<std::byte> buf) noexcept : buf_(buf) {}

    void put(std::byte byte) noexcept {
        for (unsigned i = CHAR_BIT; i-- > 0;)
            bit_((std::to_integer<unsigned>(byte) >> i & 1u) != 0u);
    }

    void put(Bytes bytes) noexcept {
        for (const std::byte byte : bytes)
            put(byte);
    }

    void put_six(std::byte six) noexcept { put(disk_byte_of_six(six)); }

    void sync(SyncRun run) noexcept {
        for (SyncRun i{}; i < run; i = i.next()) {
            two_zeros_();
            put(kSyncByte);
        }
    }

    void gap(SyncRun run) noexcept {
        for (SyncRun i{}; i < run; i = i.next()) {
            put(kSyncByte);
            two_zeros_();
        }
    }

    [[nodiscard]] BitCount count() const noexcept { return cursor_; }

private:
    void two_zeros_() noexcept {
        bit_(false);
        bit_(false);
    }

    void bit_(bool set) noexcept {
        const infra::ByteOffset at = cursor_.byte_at();
        if (infra::affine::in_bounds(infra::ByteCount{buf_.size()}, at)) {
            if (set) {
                infra::at_index(buf_, at) |= cursor_.mask();
            } else {
                infra::at_index(buf_, at) &= ~cursor_.mask();
            }
        }
        cursor_ = cursor_ + BitCount{1};
    }

    std::span<std::byte> buf_;
    BitCount cursor_{};
};

inline constexpr BitCount kWrapBits{12'288};

class TrackBits {
public:
    [[nodiscard]] static std::optional<TrackBits> of(Bytes file, TrackSlot slot) noexcept;

    [[nodiscard]] infra::ByteCount frame(std::span<std::byte> out) const noexcept;

private:
    TrackBits(Bytes stream, BitCount count) noexcept : stream_(stream), count_(count) {}

    Bytes stream_;
    BitCount count_;
};

}
