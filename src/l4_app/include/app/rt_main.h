// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

#include "app/replay/replay_ring.h"
#include "app/rt_park.h"
#include "app/types.h"
#include "hal/link_timing.h"
#include "infra/xthread/coalesced_kick.h"
#include "infra/error.h"
#include "infra/fixed_ring.h"
#include "infra/opt_ref.h"
#include "infra/park_timeout.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/seat_main.h"
#include "infra/xthread/wake_flag.h"
#include "proto/link_op.h"
#include "proto/types.h"

namespace mister::reactor {
class Executive;
class RoundTimer;
}

namespace mister::hal {
class DiskLamp;
}

namespace mister::proto::link {
class Wire;
}

namespace mister::app {

class LinkSession;
template <SeatTag Producer>
class LinkTxChannel;
class OsdWire;
class CoreFrameCounter;

namespace launcher {
class ScanoutRelay;
}
class RoundBudget;

namespace replay {
class ReplayGate;
}

namespace input {
class InputEmit;
}

class RtMain final : public xthread::SeatMain<RtMain> {
    TASTY_SEAT_RESIDENT(RT);

public:
    enum class RoundStep : std::uint8_t {
        NoteSwitchEnter,
        EdgeReset,
        SessionPoll,
        DrainOps,
        SessionTick,
        WireHeldReturn,
        ReapStorage,
        ReplayStep,
        InputRelay,
        FramesStep,
        ScanoutStep,
        LampRound,
        InputRound,
        OsdMaskPoll,
        NoteSwitchExit,
        kCount
    };

    static constexpr std::array kRoundOrder = {
        RoundStep::NoteSwitchEnter,
        RoundStep::EdgeReset,
        RoundStep::SessionPoll,
        RoundStep::DrainOps,
        RoundStep::SessionTick,
        RoundStep::WireHeldReturn,
        RoundStep::ReapStorage,
        RoundStep::ReplayStep,
        RoundStep::InputRelay,
        RoundStep::FramesStep,
        RoundStep::ScanoutStep,
        RoundStep::LampRound,
        RoundStep::InputRound,
        RoundStep::OsdMaskPoll,
        RoundStep::NoteSwitchExit,
    };

    struct Wiring {

        class ReplayEnds {
        public:
            ReplayEnds(replay::ReplayGate& gate, replay::ReplayRing::Receiver ring) noexcept
                : gate_(gate),
                  ring_(std::move(ring)) {
                if (!ring_)
                    infra::fatal(Error{Errc::busy, ERR_SITE(), 0}, "ReplayEnds: no live ring end");
            }

            [[nodiscard]] static std::optional<ReplayEnds> of(
                infra::OptRef<replay::ReplayGate> gate,
                replay::ReplayRing::Receiver ring
            ) noexcept {
                if (!gate)
                    return std::nullopt;
                return std::optional<ReplayEnds>{std::in_place, *gate, std::move(ring)};
            }

            [[nodiscard]] replay::ReplayGate& gate() const noexcept { return gate_; }

            [[nodiscard]] replay::ReplayRing::Receiver& ring() noexcept { return ring_; }

        private:
            replay::ReplayGate& gate_;
            replay::ReplayRing::Receiver ring_;
        };

        class LampEnds {
        public:
            LampEnds(hal::DiskLamp& lamp, const xthread::WakeFlag& disk_activity) noexcept
                : lamp_(lamp),
                  disk_activity_(disk_activity) {}

            [[nodiscard]] static std::optional<LampEnds> of(
                infra::OptRef<hal::DiskLamp> lamp,
                infra::OptRef<const xthread::WakeFlag> disk_activity
            ) noexcept {
                if (!lamp || !disk_activity)
                    return std::nullopt;
                return std::optional<LampEnds>{std::in_place, *lamp, *disk_activity};
            }

            [[nodiscard]] hal::DiskLamp& lamp() const noexcept { return lamp_; }

            [[nodiscard]] const xthread::WakeFlag& disk_activity() const noexcept {
                return disk_activity_;
            }

        private:
            hal::DiskLamp& lamp_;
            const xthread::WakeFlag& disk_activity_;
        };

        infra::OptRef<LinkSession> session{};
        infra::OptRef<input::InputEmit> input{};
        infra::OptRef<OsdWire> osd{};
        infra::OptRef<reactor::RoundTimer> timer{};

        infra::OptRef<xthread::CoalescedKick<SeatTag::Input, SeatTag::RT>> input_kick{};

        infra::OptRef<xthread::CoalescedKick<SeatTag::Io, SeatTag::RT>> disk_kick{};
        infra::OptRef<CoreFrameCounter> frames{};
        infra::OptRef<launcher::ScanoutRelay> scanout{};
        std::optional<ReplayEnds> replay{};
        std::optional<LampEnds> lamp{};
    };

    RtMain(
        reactor::Executive& exec,
        const std::optional<hal::LinkTimingValues>& timing,
        Wiring wiring
    ) noexcept
        : session_(wiring.session),
          input_(wiring.input),
          osd_(wiring.osd),
          timer_(wiring.timer),
          input_kick_(wiring.input_kick),
          disk_kick_(wiring.disk_kick),
          park_(exec),
          replay_(std::move(wiring.replay)),
          frames_(wiring.frames),
          scanout_(wiring.scanout),
          lamp_(std::move(wiring.lamp)),
          round_budget_words_(
              timing ? proto::FioWordCount{timing->round_budget_words} : proto::FioWordCount{}
          ) {}

    RtMain(const RtMain&) = delete;
    RtMain& operator=(const RtMain&) = delete;
    RtMain(RtMain&&) = delete;
    RtMain& operator=(RtMain&&) = delete;

    void start() noexcept;

    void round(bool tick, infra::OptRef<proto::link::Wire> lent = {});

    void drain_ops() noexcept;

    [[nodiscard]] bool off_link_holding() const noexcept { return !off_link_held_.empty(); }

    [[nodiscard]] Ex<void> pump_boot();

    [[nodiscard]] Ex<void> result() const noexcept;

    void serve(infra::OptRef<proto::link::Wire> lent = {}) noexcept;

    [[nodiscard]] bool idle() const noexcept { return true; }

    [[nodiscard]] bool stopping() const noexcept { return stopping_; }

    [[nodiscard]] infra::ParkTimeout park_ms() const noexcept { return infra::kForever; }

    [[nodiscard]] RtPark& park() noexcept { return park_; }

    [[nodiscard]] bool paused() noexcept { return false; }

    [[nodiscard]] bool pause_pending() const noexcept { return false; }

    void settle() noexcept;

    static constexpr unsigned kLinkOpBudget = 8;
    static constexpr unsigned kInputOpBudget = 2 * 6;

private:
    class OpRoundBudget final {
    public:
        explicit constexpr OpRoundBudget(unsigned ops) noexcept : ops_left_(ops) {}

        [[nodiscard]] constexpr bool exhausted() const noexcept { return ops_left_ == 0; }

        constexpr void take() noexcept { --ops_left_; }

    private:
        unsigned ops_left_;
    };

    struct RoundPass;

    bool step_(RoundStep what, RoundPass& pass, infra::OptRef<proto::link::Wire> lent);
    template <SeatTag Producer>
    void drain_(
        LinkTxChannel<Producer>& inbox,
        OpRoundBudget& budget,
        bool windows_closed
    ) noexcept;

    enum class FioStep : std::uint8_t { Quiet, Wrote, Drained };

    FioStep drain_fio_(RoundBudget& budget) noexcept;

    void replay_step_(infra::OptRef<proto::link::Wire> lent) noexcept;

    void input_step_(bool tick, infra::OptRef<proto::link::Wire> lent);

    void frames_step_(infra::OptRef<proto::link::Wire> lent) noexcept;

    void scanout_step_(infra::OptRef<proto::link::Wire> lent) noexcept;
    [[nodiscard]] bool replay_ready_() const noexcept;
    [[nodiscard]] bool switch_window_() const noexcept;
    void note_switch_() const noexcept;
    [[nodiscard]] CoreEdgeSeq core_edge_seq_() const noexcept;
    [[nodiscard]] bool session_live_() const noexcept;

    [[nodiscard]] bool front_end_() const noexcept;
    [[nodiscard]] bool wire_held_() const noexcept;

    [[nodiscard]] infra::OptRef<proto::link::Wire> lent_wire_(
        infra::OptRef<proto::link::Wire> lent
    ) noexcept;

    [[nodiscard]] bool off_link_sole_hold_() const noexcept;

    [[nodiscard]] bool off_link_crosses_(const proto::LinkOp& op) noexcept;

    [[nodiscard]] bool dat_window_held_() const noexcept;

    [[nodiscard]] bool transfer_holds_() const noexcept;

    [[nodiscard]] bool ring_may_fill_() const noexcept;

    [[nodiscard]] reactor::Executive& exec_() noexcept { return park_.exec(); }

    infra::OptRef<LinkSession> session_{};

    infra::OptRef<input::InputEmit> input_{};
    infra::OptRef<OsdWire> osd_{};

    infra::OptRef<reactor::RoundTimer> timer_{};

    infra::OptRef<xthread::CoalescedKick<SeatTag::Input, SeatTag::RT>> input_kick_{};
    infra::OptRef<xthread::CoalescedKick<SeatTag::Io, SeatTag::RT>> disk_kick_{};
    RtPark park_;
    std::optional<Wiring::ReplayEnds> replay_{};
    infra::OptRef<CoreFrameCounter> frames_{};
    infra::OptRef<launcher::ScanoutRelay> scanout_{};
    std::optional<Wiring::LampEnds> lamp_{};
    bool stopping_ = false;
    Ex<void> result_{};
    proto::FioWordCount round_budget_words_;

    std::optional<proto::LinkOp> kept_op_{};

    infra::FixedRing<proto::LinkOp, proto::kLinkTxCapacity> off_link_held_{};
};

consteval bool round_order_is_declared_order() {
    for (std::size_t i = 0; i < RtMain::kRoundOrder.size(); ++i) {
        if (RtMain::kRoundOrder[i] != static_cast<RtMain::RoundStep>(i))
            return false;
    }
    return true;
}

static_assert(
    round_order_is_declared_order(),
    "kRoundOrder must name every round step once, in the declared order"
);

static_assert(xthread::SeatBody<RtMain>);

}
