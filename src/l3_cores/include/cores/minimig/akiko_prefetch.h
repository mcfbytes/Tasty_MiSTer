// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>

#include "cores/minimig/cd_disc.h"
#include "infra/indexed_array.h"
#include "infra/seat.h"
#include "infra/serial.h"
#include "infra/tally.h"
#include "proto/types.h"

namespace mister::cores::minimig::akiko {

class AkikoPrefetch {
    TASTY_SEAT_RESIDENT(Io);

public:
    static constexpr proto::BlockCount kSectors{128};
    static constexpr std::size_t kWindows = 4;

    static constexpr proto::BlockCount kFirstFill{8};

    static constexpr proto::BlockCount kReadAhead{3};

    enum class Got : std::uint8_t { Sector, FillFailed, Unreadable };

    AkikoPrefetch() : windows_(std::make_unique<Windows>()) {}

    void invalidate() noexcept;

    [[nodiscard]] bool holds(proto::Lba lba) const noexcept { return find_(lba).has_value(); }

    [[nodiscard]] Got get(const CdDisc& disc, proto::Lba lba, RawFrame out) noexcept;

    [[nodiscard]] infra::Tally hits() const noexcept { return hits_; }

    [[nodiscard]] infra::Tally misses() const noexcept { return misses_; }

private:
    static constexpr std::size_t kSlots = kSectors / proto::BlockCount{1};

    struct WindowIndex {
        std::uint8_t v = 0;
        friend constexpr bool operator==(WindowIndex, WindowIndex) = default;
    };

    struct WindowSlot {
        std::uint8_t v = 0;

        [[nodiscard]] static constexpr WindowSlot of(proto::BlockCount offset) noexcept {
            return WindowSlot{static_cast<std::uint8_t>(offset.v)};
        }

        friend constexpr bool operator==(WindowSlot, WindowSlot) = default;
    };

    struct UseStamp {
        std::uint32_t v = 0;
        using serial_rule = infra::serial::ThroughZero<std::uint32_t>;
        using serial_order = infra::serial::Order;

        [[nodiscard]] constexpr UseStamp next() const noexcept {
            return infra::serial::next(*this);
        }

        [[nodiscard]] constexpr bool ahead_of(UseStamp earlier) const noexcept {
            return infra::serial::ahead(*this, earlier.v);
        }

        friend constexpr bool operator==(UseStamp, UseStamp) = default;
    };

    struct Window {

        struct Slot {
            bool valid = false;
            std::array<std::byte, svc::disc::kRawFrameBytes> frame{};
        };

        std::optional<proto::Lba> base{};
        UseStamp stamp{};
        proto::BlockCount ahead{};
        infra::IndexedArray<Slot, kSlots, WindowSlot> slots{};

        [[nodiscard]] constexpr bool holds(proto::Lba lba) const noexcept {
            return base && lba >= *base && lba < *base + kSectors;
        }

        [[nodiscard]] constexpr bool full() const noexcept { return ahead >= kSectors; }

        void take(proto::Lba at) noexcept;

        bool extend(const CdDisc& disc, proto::BlockCount n) noexcept;

        [[nodiscard]] constexpr Slot& slot(proto::Lba lba) noexcept {
            return slots[WindowSlot::of(lba - *base)];
        }
    };

    using Windows = infra::IndexedArray<Window, kWindows, WindowIndex>;

    [[nodiscard]] std::optional<WindowIndex> find_(proto::Lba lba) const noexcept;

    [[nodiscard]] WindowIndex evict_(std::optional<WindowIndex> keep = {}) const noexcept;

    void read_ahead_(const CdDisc& disc, WindowIndex current) noexcept;

    std::unique_ptr<Windows> windows_;
    UseStamp lru_{};
    std::optional<proto::Lba> last_{};
    infra::Tally hits_{};
    infra::Tally misses_{};
};

}
