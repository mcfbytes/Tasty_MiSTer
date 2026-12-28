// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/fio_cheat_sink.h"

#include "cores/cheat_geometry.h"
#include "infra/prelude.h"
#include "proto/link/cheat_feed.h"
#include "proto/link/link_line.h"
#include "proto/link/wire.h"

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
    proto::link::Wire& wire,
    std::span<const std::uint8_t> table,
    CheatUnit unit,
    proto::link::CheatFeed& feed
) {
    TASTY_SEAT_BODY(FioCheatSink);

    (void)unit;
    using Line = proto::link::LinkLine;

    if (!wire.take_window(Line::Window::Cheats)) {
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    }

    const auto opened = feed.open(wire.port(), table);
    Line& line = wire.line();
    if (!feed.held())
        line.release(Line::Window::Cheats);
    line.note(wire.port(), Line::Word::Download);
    if (!opened)
        return std::unexpected(opened.error());
    sends_.add();
    bytes_ += table.size();
    return {};
}

}
