// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "cores/core.h"
#include "cores/megadrive/mdp_command_seat.h"
#include "cores/pcm_feed.h"
#include "cores/pcm_wire_rows.h"
#include "cores/stream_load.h"
#include "cores/stream_tx_record.h"
#include "hal/types.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"
#include "proto/uio_opcodes.h"
#include "svc/types.h"

namespace mister::cores::megadrive {

class MegaDriveCore final : public Core, public IPcmWireRows, public IStreamLoad {
    TASTY_SEAT_RESIDENT(RT);

public:
    MegaDriveCore(const CoreProfile& p, const HostServices& h) : Core(p, h) {}

    static constexpr std::uint16_t kCmdStatus = mdp::CommandSeat::kCmdStatus;
    static constexpr std::uint16_t kCmdAck = mdp::CommandSeat::kCmdAck;
    static constexpr std::uint16_t kCmdAudio = mdp::CommandSeat::kCmdAudio;

    static constexpr std::uint32_t kAckTicks = mdp::CommandSeat::kAckTicks;

    [[nodiscard]] Ex<proto::SessionParams> stream_opening(const StreamAsk& ask) override;
    void stream_closed(proto::link::Wire& wire, const StreamLoadEnd& end) noexcept override;

    [[nodiscard]] proto::FileSize bytes_sent() const noexcept { return tx_.bytes(); }

    [[nodiscard]] infra::Tally transfers() const noexcept { return transfers_; }

    [[nodiscard]] infra::Tally status_reads() const noexcept { return seat_.status_reads(); }

    [[nodiscard]] infra::Tally acks() const noexcept { return seat_.acks(); }

    [[nodiscard]] infra::Tally exchanges() const noexcept { return seat_.exchanges(); }

    [[nodiscard]] infra::Tally wire_faults() const noexcept { return seat_.wire_faults(); }

    [[nodiscard]] infra::Tally feed_arms() const noexcept { return seat_.feed_arms(); }

    [[nodiscard]] infra::Tally feed_refusals() const noexcept { return seat_.feed_refusals(); }

    [[nodiscard]] infra::Tally feed_deferrals() const noexcept { return seat_.feed_deferrals(); }

    [[nodiscard]] bool feed_rearm_pending() const noexcept { return seat_.feed_rearm_pending(); }

    [[nodiscard]] infra::Tally play_refusals() const noexcept { return seat_.play_refusals(); }

    [[nodiscard]] infra::Tally ack_timeouts() const noexcept { return seat_.ack_timeouts(); }

    [[nodiscard]] infra::Tally stranded_drops() const noexcept { return seat_.stranded_drops(); }

    [[nodiscard]] bool ack_pending() const noexcept { return seat_.ack_pending(); }

    [[nodiscard]] std::optional<svc::TrackNumber> current_track() const noexcept {
        return seat_.current_track();
    }

    [[nodiscard]] bool paused() const noexcept { return seat_.paused(); }

private:
    [[nodiscard]] Ex<void> do_adopt(proto::link::Wire& wire, const CoreAdopt& a) override;

    [[nodiscard]] infra::OptRef<IStreamLoad> on_stream_load() noexcept override {
        return infra::OptRef<IStreamLoad>{*this};
    }

    [[nodiscard]] Ex<void> on_mount(
        proto::link::Wire& wire,
        IoIndex slot,
        const MountedPath& p
    ) override;

    [[nodiscard]] proto::FileSize on_last_tx_bytes() const noexcept override {
        return tx_bytes_of(tx_);
    }

    [[nodiscard]] svc::Crc32 on_last_tx_crc() const noexcept override { return tx_crc_of(tx_); }

    [[nodiscard]] infra::OptRef<IPcmWireRows> on_pcm_wire_rows() noexcept override {
        return infra::OptRef<IPcmWireRows>{*this};
    }

    void service_pcm_tick(proto::link::Wire& wire) noexcept override;

    [[nodiscard]] infra::OptRef<IPcmFeed> feed() noexcept;

    StreamTxRecord tx_;
    FixedStr<1024, StrFit::Clip> path_{};
    infra::Tally transfers_{};
    proto::FioIndexByte last_index_{};

    mdp::CommandSeat seat_{};
};

}
