// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <optional>
#include <span>

#include "hal/spi_transport.h"
#include "infra/byte_count.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/link/download_session.h"

namespace mister::proto::link {

class CheatFeed {
    TASTY_SEAT_RESIDENT(RT);

public:
    static constexpr infra::ByteCount kMaxBytes{2048};

    CheatFeed() noexcept = default;
    CheatFeed(const CheatFeed&) = delete;
    CheatFeed& operator=(const CheatFeed&) = delete;

    [[nodiscard]] Ex<void> open(hal::ISpiTransport& link, std::span<const std::uint8_t> table);

    [[nodiscard]] bool held() const noexcept { return ds_.has_value(); }

    [[nodiscard]] Ex<bool> resume(hal::ISpiTransport& link);

    void abandon(hal::ISpiTransport& link) noexcept;

private:
    std::optional<DownloadSession> ds_;
    std::array<std::uint8_t, kMaxBytes.size()> held_bytes_{};
    std::span<const std::uint8_t> rest_;
};

}
