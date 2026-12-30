// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <utility>

#include "app/pcm/pcm_command.h"
#include "app/pcm/pcm_ring_worker.h"
#include "infra/message_sum.h"
#include "infra/seat.h"
#include "infra/tally.h"

namespace mister::app::pcm {

template <class S>
concept PcmCommandSink = requires(S& s, const PcmCommand& m) {
    s.on(std::declval<const PcmCommand::Play&>());
    s.on(std::declval<const PcmCommand::Stop&>());
    s.on(std::declval<const PcmCommand::Resume&>());
    s.on(std::declval<const PcmCommand::AttachRing&>());
    s.on(std::declval<const PcmCommand::AttachSource&>());
    s.misrouted(m);
};

using PcmCommandRoutes = infra::AllRouted;

struct DrainSink {
    TASTY_SEAT_RESIDENT(Pcm);
    PcmRingWorker& worker;
    infra::Tally discarded{};

    void on(const PcmCommand::Play&) noexcept { discarded.add(); }

    void on(const PcmCommand::Stop&) noexcept { discarded.add(); }

    void on(const PcmCommand::Resume&) noexcept { discarded.add(); }

    void on(const PcmCommand::AttachRing& a) noexcept { worker.on(a); }

    void on(const PcmCommand::AttachSource& a) noexcept { worker.on(a); }

    void misrouted(const PcmCommand& c) noexcept {
        TASTY_SEAT_BODY(DrainSink);
        worker.misrouted(c);
    }
};

}
