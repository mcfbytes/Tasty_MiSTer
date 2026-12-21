// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/fio_cheat_sink.h"

#include "cores/cheat_geometry.h"
#include "infra/prelude.h"
#include "proto/link/cheat_feed.h"
#include "proto/link/spi_fio_queue.h"

namespace mister::cores {

static_assert(
    CheatGeometry{}.unit.whole(proto::FileSize{kCheatTableBytes}),
    "req: the default unit divides the table exactly"
);
static_assert(
    clamp_cheat_geometry(16, 128).max_active == kCheatDefaultMaxActive,
    "req: the default pair sits ON the cap, not under it"
);
static_assert(
    infra::ByteCount{kCheatTableBytes} == proto::link::CheatFeed::kMaxBytes,
    "one table bound: the feed copies at most the table"
);

Ex<void> FioCheatSink::apply(
    std::span<const std::uint8_t> table,
    CheatUnit unit,
    proto::link::CheatFeed& feed
) {
    TASTY_SEAT_BODY(FioCheatSink);

    (void)unit;

    if (queue_->tenant_holds_fio()) {
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    }
    (void)queue_->flush();

    if (auto r = feed.open(*link_, table); !r)
        return std::unexpected(r.error());
    sends_.add();
    bytes_ += table.size();
    return {};
}

}
