// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "svc/disk_image.h"

namespace mister::svc {

enum class PayloadReach : std::uint8_t { Declared, ToFileEnd };

class PayloadWindowImage final : public IDiskImage {
    TASTY_SEAT_RESIDENT(Io);

public:
    PayloadWindowImage(
        std::unique_ptr<IDiskImage> file,
        proto::FileOffset payload,
        proto::FileSize extent
    ) noexcept;

    [[nodiscard]] FileSize size() const noexcept override;
    [[nodiscard]] bool writable() const noexcept override;
    [[nodiscard]] Ex<infra::ByteCount> read_at(
        proto::FileOffset at,
        std::span<std::byte> dst
    ) override;
    [[nodiscard]] Ex<infra::ByteCount> write_at(
        proto::FileOffset at,
        std::span<const std::byte> src
    ) override;

private:
    std::unique_ptr<IDiskImage> file_;
    proto::FileOffset payload_;
    proto::FileSize extent_;
};

}
