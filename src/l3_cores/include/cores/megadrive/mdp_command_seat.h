// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "cores/megadrive/md_cmd_flags.h"
#include "cores/megadrive/owed_answer.h"
#include "cores/pcm_feed.h"
#include "cores/pcm_feed_state.h"
#include "hal/spi_transport.h"
#include "hal/types.h"
#include "infra/fixed_str.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "proto/types.h"
#include "proto/uio_opcodes.h"
#include "svc/types.h"

namespace mister::cores::megadrive::mdp {

class CommandSeat {
    TASTY_SEAT_RESIDENT(RT);

public:
    static constexpr std::uint16_t kCmdStatus = 0x60;
    static constexpr std::uint16_t kCmdAck = static_cast<std::uint16_t>(proto::UioOp::DmaWrite);
    static constexpr std::uint16_t kCmdAudio = static_cast<std::uint16_t>(proto::UioOp::DmaRead);

    static constexpr std::uint32_t kAckTicks = 75;

    void rearm(std::string_view path, IPcmFeed& fd) noexcept;

    void tick(hal::ISpiTransport& link, IPcmFeed& fd) noexcept;

    [[nodiscard]] infra::Tally status_reads() const noexcept { return status_reads_; }

    [[nodiscard]] infra::Tally acks() const noexcept { return acks_; }

    [[nodiscard]] infra::Tally exchanges() const noexcept { return exchanges_; }

    [[nodiscard]] infra::Tally wire_faults() const noexcept { return wire_faults_; }

    [[nodiscard]] infra::Tally feed_arms() const noexcept { return feed_arms_; }

    [[nodiscard]] infra::Tally feed_refusals() const noexcept { return feed_refusals_; }

    [[nodiscard]] infra::Tally feed_deferrals() const noexcept { return feed_deferrals_; }

    [[nodiscard]] bool feed_rearm_pending() const noexcept { return sheet_.owed(); }

    [[nodiscard]] infra::Tally play_refusals() const noexcept { return play_refusals_; }

    [[nodiscard]] infra::Tally ack_timeouts() const noexcept { return ack_timeouts_; }

    [[nodiscard]] infra::Tally stranded_drops() const noexcept {
        return play_.stranded_drops().sum(sheet_.stranded_drops());
    }

    [[nodiscard]] bool ack_pending() const noexcept { return play_.owed(); }

    [[nodiscard]] std::optional<svc::TrackNumber> current_track() const noexcept {
        return current_track_;
    }

    [[nodiscard]] bool paused() const noexcept { return paused_; }

private:
    struct PlayAct {
        svc::TrackNumber track{};
        bool loop = false;
        infra::Tally served_before{};
    };

    struct SheetAct {
        FixedStr<1024, StrFit::Clip> name{};
    };

    struct Status {

        struct Words {
            hal::LinkWord track_flags;
            hal::LinkWord fade_volume;
        };

        std::optional<svc::TrackNumber> track{};
        md::CmdFlags flags{};
        std::uint8_t fade = 0;
        std::uint8_t volume = 0;

        [[nodiscard]] static Status of(Words w) noexcept;
    };

    void retry_feed_(IPcmFeed& fd) noexcept;
    [[nodiscard]] std::optional<Status> read_status_(hal::ISpiTransport& link) noexcept;
    void send_ack_(
        hal::ISpiTransport& link,
        std::optional<svc::TrackNumber> track,
        bool playing
    ) noexcept;
    void pump_(hal::ISpiTransport& link, IPcmFeed& fd) noexcept;

    void hold_play_(hal::ISpiTransport& link) noexcept;
    void arm_play_(
        hal::ISpiTransport& link,
        IPcmFeed& fd,
        svc::TrackNumber track,
        bool loop
    ) noexcept;

    void answer_no_play_(hal::ISpiTransport& link) noexcept;

    [[nodiscard]] proto::ActKey mint_() noexcept { return next_gen_ = next_gen_.next(); }

    infra::Tally status_reads_{};
    infra::Tally acks_{};
    infra::Tally exchanges_{};
    infra::Tally wire_faults_{};
    infra::Tally feed_arms_{};
    infra::Tally feed_refusals_{};
    infra::Tally feed_deferrals_{};
    infra::Tally play_refusals_{};
    infra::Tally ack_timeouts_{};

    std::optional<svc::TrackNumber> current_track_{};
    bool paused_ = false;

    proto::ActKey next_gen_{};
    detail::OwedAnswer<PlayAct, kAckTicks> play_;
    detail::OwedAnswer<SheetAct, kAckTicks> sheet_;
};

}
