// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "hal/reg_field.h"
#include "infra/error.h"
#include "infra/listed_enum.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/video/adv7513_io.h"
#include "svc/types.h"

namespace mister::svc::video {

namespace edid {

inline constexpr std::size_t kBlockBytes = 128;
inline constexpr std::size_t kExtensionCountAt = 126;

enum class ExtensionTag : std::uint8_t { Cta = 0x02 };

[[nodiscard]] constexpr std::optional<ExtensionTag> extension_tag_of(std::byte b) noexcept {
    constexpr std::array kAll{ExtensionTag::Cta};
    return infra::listed_enum_of(kAll, std::to_integer<std::uint8_t>(b));
}

static_assert(!extension_tag_of(std::byte{0x70}));

inline constexpr std::size_t kCtaDtdOffsetAt = 2;
inline constexpr std::size_t kCtaFirstDataBlock = 4;

enum class DataBlockTag : std::uint8_t { VendorSpecific = 0x03, Extended = 0x07 };

struct DataBlockHeader {
    std::uint8_t v = 0;
    static constexpr hal::RegField<std::uint8_t> kTag{.lsb = 5, .mask = 0x07};
    static constexpr hal::RegField<std::uint8_t> kLength{.lsb = 0, .mask = 0x1F};

    [[nodiscard]] static constexpr DataBlockHeader of(std::byte b) noexcept {
        return DataBlockHeader{std::to_integer<std::uint8_t>(b)};
    }

    [[nodiscard]] constexpr std::optional<DataBlockTag> tag() const noexcept {
        constexpr std::array kAll{DataBlockTag::VendorSpecific, DataBlockTag::Extended};
        return infra::listed_enum_of(kAll, kTag.get(v));
    }

    [[nodiscard]] constexpr std::optional<std::span<const std::byte>> payload_in(
        std::span<const std::byte> after
    ) const noexcept {
        if (after.size() < std::size_t{kLength.get(v)})
            return std::nullopt;
        return after.first(std::size_t{kLength.get(v)});
    }

    friend constexpr bool operator==(DataBlockHeader, DataBlockHeader) = default;
};

static_assert(!DataBlockHeader::of(std::byte{0x20}).tag());

inline constexpr std::size_t kOuiBytes = 3;

}

inline constexpr std::size_t kEdidBlocksPerSegment = 2;
inline constexpr std::size_t kEdidSegmentBytes = kEdidBlocksPerSegment * edid::kBlockBytes;

inline constexpr std::size_t kMaxEdidSegments = 8;

using EdidSegment = std::array<std::byte, kEdidSegmentBytes>;

struct EdidSegmentCount {
    std::uint8_t v = 0;

    [[nodiscard]] static constexpr EdidSegmentCount announced_by(const EdidSegment& base) noexcept {
        const std::size_t blocks = 1u
            + std::to_integer<std::uint8_t>(base[edid::kExtensionCountAt]);
        const std::size_t segments = (blocks + kEdidBlocksPerSegment - 1u) / kEdidBlocksPerSegment;
        return EdidSegmentCount{
            static_cast<std::uint8_t>(segments > kMaxEdidSegments ? kMaxEdidSegments : segments)
        };
    }

    [[nodiscard]] constexpr bool empty() const noexcept { return v == 0; }

    friend constexpr bool operator==(EdidSegmentCount, EdidSegmentCount) = default;
};

static_assert(kMaxEdidSegments <= std::size_t{255}, "a segment count is one byte");

class EdidStore {
    TASTY_SEAT_EXEMPT(component);

public:
    [[nodiscard]] Ex<void> refresh(const adv7513::Io& io);

    [[nodiscard]] std::optional<std::span<const std::byte>> current() const noexcept;

    Generation generation() const noexcept { return gen_; }

    static constexpr std::chrono::milliseconds kReadyTimeout{500};
    static constexpr std::chrono::microseconds kReadyPoll{10'000};
    static constexpr std::chrono::microseconds kTriggerSettle{1'000};
    static constexpr std::chrono::milliseconds kRetryDelay{100};
    static constexpr int kMaxRetries = 20;

    infra::Tally ready_timeouts() const noexcept { return ready_timeouts_; }

    std::span<const std::byte> full() const noexcept;

private:
    [[nodiscard]] Ex<bool> read_segment(
        const adv7513::Io& io,
        std::uint8_t segment,
        std::span<std::byte> out
    );

    Generation gen_{};
    std::array<EdidSegment, kMaxEdidSegments> segments_{};
    EdidSegmentCount segments_live_{};
    infra::Tally ready_timeouts_{};
};

}
