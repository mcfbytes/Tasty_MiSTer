// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <utility>

#include "app/core_frame_counter.h"
#include "app/pad_relay_tally.h"
#include "app/replay/epoch_rule.h"
#include "app/replay/frame_reference.h"
#include "app/replay/replay_control.h"
#include "app/replay/replay_msg.h"
#include "app/replay_status.h"
#include "app/round_words.h"
#include "hal/spi_transport.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "proto/link/frame_counter_read.h"
#include "proto/link/joystick_port.h"
#include "proto/late_answers.h"
#include "proto/link_op.h"
#include "proto/types.h"
#include "reactor/frame_clock.h"
#include "reactor/tick.h"
#include "svc/types.h"

namespace mister::svc::input {
class InputEmitter;
}

namespace mister::app::replay {

class ReplayGate {
    TASTY_SEAT_RESIDENT(RT);

public:
    struct Wiring {
        CoreFrameCounter& frames;
        svc::input::InputEmitter& emitter;
        const os::IClock& clock;
        const ReplayControlCell& control;
        ReplayStatusCell& status;
        infra::OptRef<const reactor::FrameCell> vsync{};

        infra::OptRef<const PadRelayTally> relay{};
    };

    static constexpr unsigned kReplayBudget = 8;

    static constexpr proto::FioWordCount kMaxRoundWords = 2u
            * proto::link::FrameCounterRead::kReadWords
        + proto::FioWordCount{
            (kReplayBudget + 2) * kReplayPorts * proto::link::JoystickPort::kMaxDigitalPushWords
        };

    static constexpr CoreFrameCount kAliasFrames{200};

    static constexpr std::chrono::nanoseconds kTickNs{reactor::kTickNs};

    static constexpr CoreFrameCount kFloorBack{1};

    static constexpr std::chrono::nanoseconds kSilenceSlackNs = 2 * kTickNs;
    static constexpr std::chrono::nanoseconds kSilenceWindowNs{1'000'000'000};

    static constexpr std::chrono::nanoseconds kSlipNs = 2 * kTickNs;

    static constexpr std::chrono::nanoseconds kGapNs = 2 * kTickNs;

    explicit ReplayGate(Wiring w) noexcept : w_(std::move(w)) {}

    ReplayGate(const ReplayGate&) = delete;
    ReplayGate& operator=(const ReplayGate&) = delete;

    void tick(
        hal::ISpiTransport& link,
        bool ready,
        CoreEdgeSeq core_edge_seq,
        proto::LateAnswers late = {},
        std::optional<std::uint32_t> queued = std::nullopt
    ) noexcept;
    [[nodiscard]] bool wants_record() const noexcept;

    [[nodiscard]] proto::FioWordCount take_round_words() noexcept { return round_words_.take(); }

    void on(const ReplayMsg::Arm& a, const ReplayMsg::Head& h, hal::ISpiTransport&) noexcept;
    void on(const ReplayMsg::Input& r, const ReplayMsg::Head& h, hal::ISpiTransport& link) noexcept;
    void on(const ReplayMsg::End& e, const ReplayMsg::Head& h, hal::ISpiTransport&) noexcept;
    void misrouted(const ReplayMsg&, hal::ISpiTransport&) noexcept;

    void settle(hal::ISpiTransport& link) noexcept;

    void note_download_end(hal::ISpiTransport& link, proto::FioIndexByte wire_index) noexcept;

    void note_core_reset(hal::ISpiTransport& link) noexcept;

    [[nodiscard]] bool suppresses(const proto::LinkOp& op) noexcept;

    [[nodiscard]] bool armed() const noexcept { return level_ != ReplayLevel::Idle; }

    [[nodiscard]] const ReplayStatus& status() const noexcept { return status_; }

private:
    struct ArmFacts {
        svc::PlayerMask ports{};
        proto::IoIndex rom = kNoRomSlot;
        bool vsync_ok = false;
        MovieSpan lead{};
        std::chrono::nanoseconds offset{};
        std::chrono::nanoseconds tick{};
        EpochRule epoch{};
        ReplayMsg::PowerOnEvent event = ReplayMsg::PowerOnEvent::LoadEnd;
        CoreFrameCount floor_back{};
        WideMovieFrame pre_epoch_below{};
        std::chrono::nanoseconds alias{};
        FrameReference::Dating dating{};

        [[nodiscard]] static std::optional<ArmFacts> of(const ReplayMsg::Arm& a) noexcept;

        [[nodiscard]] bool admits(proto::FioIndexByte wire) const noexcept;
        [[nodiscard]] bool untimed(const EpochRule::Pick& p) const noexcept;
    };

    struct Run {
        FrameReference ref{};
        FrameReference::Instant began{};
        std::optional<CoreFrameCount> epoch{};
        infra::Tally blk_base{};
        std::optional<FrameReference::Instant> tick{};
        std::chrono::nanoseconds gap{};
        WideMovieFrame mf = kNoWideMovieFrame;
        WideMovieFrame covered = kNoWideMovieFrame;
        WideMovieFrame underrun_at = kNoWideMovieFrame;
        std::optional<ReplayMsg::Input> held{};
        std::optional<MoviePosition> end{};
        infra::Tally relay_acked_seen{};
        infra::Tally relay_superseded_seen{};
    };

    void sample_control_() noexcept;
    [[nodiscard]] bool sample_ref_(hal::ISpiTransport& link) noexcept;
    void begin_run_(hal::ISpiTransport& link) noexcept;
    void decide_epoch_(hal::ISpiTransport& link, FrameReference::Step step) noexcept;
    void decide_silence_(hal::ISpiTransport& link, FrameReference::Step step) noexcept;

    [[nodiscard]] infra::OptRef<const FrameReference::Dating> dating_() const noexcept;
    [[nodiscard]] bool due_(const ReplayMsg::Input& r) const noexcept;
    void apply_(hal::ISpiTransport& link, const ReplayMsg::Input& r) noexcept;
    void write_(hal::ISpiTransport& link, const ReplayMsg::Input& r) noexcept;
    void write_masks_(
        hal::ISpiTransport& link,
        const std::array<proto::JoyMask, kReplayPorts>& mask,
        svc::PlayerMask ports
    ) noexcept;
    void force_release_(hal::ISpiTransport& link, svc::PlayerMask ports) noexcept;
    void count_write_(const Ex<bool>& out, std::uint32_t held_before) noexcept;
    void note_late_(MoviePosition first) noexcept;
    void note_gap_() noexcept;
    void note_depth_() noexcept;

    void note_relay_() noexcept;

    [[nodiscard]] bool relay_owes_() const noexcept;
    void disarm_(hal::ISpiTransport& link, ReplayEnd why, bool release) noexcept;
    [[nodiscard]] bool pre_epoch_(MoviePosition frame) const noexcept;
    [[nodiscard]] bool live_() const noexcept;

    [[nodiscard]] std::chrono::nanoseconds end_to_edge_() const noexcept;
    [[nodiscard]] std::chrono::nanoseconds into_frame_() const noexcept;

    [[nodiscard]] std::chrono::nanoseconds since_offset_() const noexcept;

    [[nodiscard]] Ex<proto::FrameCount> read_counter_(hal::ISpiTransport& link) noexcept;

    [[nodiscard]] static Wrapping wrap_(proto::FrameCount c) noexcept;

    Wiring w_;
    ReplayControlCell::Reader control_seen_{};
    ReplayControl ctrl_{};
    ReplayStatus status_{};
    bool dirty_ = false;

    ReplayLevel level_ = ReplayLevel::Idle;
    ControlGeneration gen_{};

    svc::PlayerMask release_ports_{};
    CoreEdgeSeq edge_seq_{};

    ArmFacts facts_{};

    Run run_{};
    infra::Tally blk_seen_{};

    os::RawMonotonicClock::time_point now_{};
    bool ready_ = false;
    RoundWords round_words_{};
    std::optional<std::uint32_t> queued_{};
};

}
