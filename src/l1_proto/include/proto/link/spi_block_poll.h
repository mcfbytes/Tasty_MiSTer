// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <optional>

#include "infra/error.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/prelude.h"
#include "hal/spi_transport.h"
#include "proto/block_backing.h"
#include "proto/block_geometry.h"
#include "proto/block_roles.h"
#include "proto/sd_request.h"
#include "proto/types.h"

namespace mister::proto::link {

struct DecodeCounters {
    infra::Tally stock_requests{};
    infra::Tally config_requests{};
    infra::Tally oversize_requests{};
};

class SpiBlockPoll {
    TASTY_SEAT_RESIDENT(RT);

public:
    struct Decode {
        bool decoded = false;
        SdRequest req;
        SectorAck ack{};
        BlockSize block_size{kDefaultBlockBytes};
        WindowPolicy policy = WindowPolicy::Image;
    };

    [[nodiscard]] Ex<Decode> poll(
        hal::ISpiTransport& link,
        IBlockRoles& roles,
        const SlotServers& servers,
        FileSize slot0_file,
        std::optional<SdStatusWord> known = std::nullopt
    );

    const DecodeCounters& diagnostics() const noexcept { return diag_; }

    [[nodiscard]] Ex<void> send_config(hal::ISpiTransport& link, FileSize slot0_file);

private:
    DecodeCounters diag_{};
};

}
