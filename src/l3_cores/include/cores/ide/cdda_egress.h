// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "cores/ide/atapi_drive.h"
#include "infra/seat.h"
#include "infra/byte_count.h"
#include "infra/byte_offset.h"
#include "proto/disk_act.h"
#include "proto/disk_address.h"
#include "svc/disc/track.h"

namespace mister::cores::ide {

class CddaEgress final {
    TASTY_SEAT_RESIDENT(Io);

public:
    static constexpr infra::ByteCount kPiece{proto::kDiskActBytes};

    static constexpr infra::ByteCount kSampleBytes{sizeof(std::int16_t)};
    static constexpr infra::ByteCount kPairBytes{2 * sizeof(std::int16_t)};
    static_assert(kPairBytes.divides(svc::disc::kRawFrameBytes), "a frame is whole stereo pairs");
    static_assert(kPairBytes.divides(proto::kDiskActBytes), "a piece is whole stereo pairs");
    static_assert(
        kPairBytes.divides(svc::disc::kRawFrameBytes % proto::kDiskActBytes),
        "a frame's last piece is whole stereo pairs"
    );

    CddaEgress() noexcept = default;
    CddaEgress(const CddaEgress&) = delete;
    CddaEgress& operator=(const CddaEgress&) = delete;

    struct Piece {
        std::span<const std::byte> bytes{};
        bool last = false;
    };

    [[nodiscard]] bool stage(AtapiDrive& drive) noexcept;

    [[nodiscard]] std::optional<Piece> next() noexcept;

    [[nodiscard]] proto::DiskAct next_act(
        proto::DiskAddress fifo,
        std::span<std::byte, proto::kDiskActBytes> bytes
    ) noexcept;

    [[nodiscard]] bool pending() const noexcept { return sent_ != kSpent; }

    void clear() noexcept { sent_ = kSpent; }

private:
    static constexpr infra::ByteOffset kSpent{svc::disc::kRawFrameBytes};

    void level_(AtapiDrive::Volumes volumes) noexcept;

    std::array<std::byte, svc::disc::kRawFrameBytes> frame_{};

    infra::ByteOffset sent_ = kSpent;
};

}
