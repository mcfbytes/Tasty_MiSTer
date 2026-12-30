// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/act_keys.h"
#include "app/event.h"
#include "app/link_tx_channel.h"
#include "app/ocram_lane_writer.h"
#include "app/owner_crossings.h"
#include "app/owner_tally.h"
#include "app/window_tally.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "os/clock.h"
#include "os/epoll_set.h"

namespace mister::app {

struct OwnerIo {
    TASTY_SEAT_RESIDENT(Main);

    struct Ends {
        LinkTxChannel<SeatTag::Main>& inbox;
        EventQueue<SeatTag::Main>& events;
        OwnerCrossings& counts;
        WindowTally::Cell& windows;
        infra::OptRef<const os::EpollSet> doorbells{};
        infra::OptRef<const os::IClock> clock{};
    };

    explicit OwnerIo(const Ends& ends) noexcept
        : inbox(ends.inbox),
          events(ends.events.producer()),
          tally(ends.counts),
          windows(ends.windows),
          lane(
              OcramLaneWriter::Wiring{
                  .doorbells = ends.doorbells,
                  .inbox = infra::OptRef<const LinkTxChannel<SeatTag::Main>>{ends.inbox},
                  .clock = ends.clock
              }
          ) {}

    OwnerIo(const OwnerIo&) = delete;
    OwnerIo& operator=(const OwnerIo&) = delete;

    LinkTxChannel<SeatTag::Main>& inbox;
    EventQueue<SeatTag::Main>::Producer events;
    OwnerTally tally;
    ActKeys act_keys{};
    WindowTally windows;

    OcramLaneWriter lane;
};

}
