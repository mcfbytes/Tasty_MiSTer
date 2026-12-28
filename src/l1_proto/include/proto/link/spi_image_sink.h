// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <span>

#include "infra/error.h"
#include "infra/seat.h"
#include "infra/prelude.h"
#include "proto/link/download_session.h"
#include "proto/link/wire.h"
#include "proto/image_sink.h"

namespace mister::proto::link {

class SpiImageSink final : public IImageSink {
    TASTY_SEAT_RESIDENT(RT);

public:
    [[nodiscard]] Ex<void> begin(
        Wire& wire,
        WideIoIndex index,
        const SessionParams& params
    ) override;
    [[nodiscard]] Ex<void> write(Wire& wire, std::span<const std::uint8_t> data) override;
    [[nodiscard]] Ex<void> end(Wire& wire) override;
    [[nodiscard]] Ex<std::size_t> write_taken(
        Wire& wire,
        std::span<const std::uint8_t> data
    ) override;

    [[nodiscard]] bool active() const noexcept { return ds_.has_value() && ds_->active(); }

private:
    void note_word_(Wire& wire) noexcept;

    std::optional<DownloadSession> ds_;
};

}
