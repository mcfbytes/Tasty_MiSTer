// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <tuple>
#include <utility>

#include "app/disk_attach_seq.h"
#include "app/disk_relay.h"
#include "app/disk_turns.h"
#include "app/disk_words.h"
#include "cores/disk_port.h"
#include "cores/disk_servant.h"
#include "hal/spi_transport.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/counter.h"
#include "infra/xthread/polled.h"
#include "infra/xthread/park_wake.h"
#include "os/clock.h"
#include "proto/disk_protocol.h"
#include "proto/disk_protocol_row.h"
#include "proto/link/frame_route.h"
#include "proto/types.h"
#include "svc/io_coworker.h"

namespace mister::app {

class DiskRelays final : public svc::IIoCoworker {
    TASTY_SEAT_MEDIATOR(RT, Io);

public:
    using Relays = std::array<DiskRelay, std::tuple_size_v<decltype(proto::kDiskProtocols)>>;

    static constexpr proto::FioWordCount kMaxRoundWords = DiskRelay::kMaxRoundWords
        + DiskRelay::kIdlePassWords;

    static constexpr proto::FioWordCount kMaxFrameWords = DiskRelay::kMaxFrameWords;

    DiskRelays(
        xthread::Polled polled,
        const os::IClock& clock,
        infra::OptRef<DiskRelay::RtKick> rt_kick = {}
    ) noexcept
        : relays_(make_(
              polled,
              turns_,
              clock,
              rt_kick,
              std::make_index_sequence<std::tuple_size_v<Relays>>{}
          )) {}

    DiskRelays(
        xthread::WakeRef<SeatTag::Io> io_wake,
        const os::IClock& clock,
        infra::OptRef<DiskRelay::RtKick> rt_kick = {}
    ) noexcept
        : relays_(make_(
              io_wake,
              turns_,
              clock,
              rt_kick,
              std::make_index_sequence<std::tuple_size_v<Relays>>{}
          )) {}

    void seal_boot_pump() noexcept { sealed_ = true; }

    void pump_on_caller() noexcept;

    [[nodiscard]] cores::DiskPorts ports() noexcept;

    DiskAttachSeq attach(
        const cores::DiskServantSet& servants,
        infra::OptRef<DiskWordSet> words = {}
    ) noexcept;

    void follow() noexcept;

    void see_played(os::RawMonotonicClock::time_point round_at) noexcept;

    void bind_frames(infra::OptRef<proto::link::FrameRoute> frames) noexcept;

    DiskAttachSeq detach() noexcept;

    [[nodiscard]] bool settle_attach(DiskAttachSeq order) noexcept;

    [[nodiscard]] proto::FioWordCount take_round_words() noexcept;

    [[nodiscard]] bool answer_home() const noexcept;

    [[nodiscard]] bool order_leaving() noexcept;

    [[nodiscard]] bool order_restarting() noexcept;
    [[nodiscard]] bool leaving_owed() const noexcept;

    [[nodiscard]] bool image_waits() const noexcept;
    void play_image(hal::ISpiTransport& port) noexcept;
    void restart_image() noexcept;

    void serve() noexcept override;
    [[nodiscard]] bool idle() const noexcept override;

    [[nodiscard]] infra::OptRef<DiskRelay> relay(proto::DiskProtocol protocol) noexcept;

    [[nodiscard]] std::uint32_t sealed_pumps() const noexcept { return sealed_pumps_.get(); }

private:
    template <class Wake, std::size_t... I>
    [[nodiscard]] static Relays make_(
        Wake& wake,
        DiskTurns& turns,
        const os::IClock& clock,
        infra::OptRef<DiskRelay::RtKick> rt_kick,
        std::index_sequence<I...>
    ) noexcept {
        return Relays{DiskRelay{wake, proto::kDiskProtocols[I], turns, clock, rt_kick}...};
    }

    bool sealed_ = false;
    xthread::Counter sealed_pumps_{};

    DiskAttachSeq order_{};

    DiskTurns turns_{};
    Relays relays_;
};

}
