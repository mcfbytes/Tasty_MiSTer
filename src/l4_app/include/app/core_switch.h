// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

#include "app/all_leases_home.h"
#include "app/bitstream_programmer.h"
#include "app/core_builder.h"
#include "app/event.h"
#include "app/link_tx_channel.h"
#include "app/owner_io.h"
#include "app/park_receipt.h"
#include "app/bitstream_resolve.h"
#include "app/switch_park.h"
#include "app/types.h"
#include "app/ui_request.h"
#include "hal/after_black.h"
#include "hal/entry_verdict.h"
#include "hal/rbf_digest.h"
#include "hal/thread_map.h"
#include "infra/error.h"
#include "infra/message_sum.h"
#include "infra/opt_ref.h"
#include "infra/seat_set.h"
#include "infra/tally.h"
#include "infra/xthread/pause_gen.h"
#include "infra/xthread/pause_latch.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "os/clock.h"
#include "os/deadline.h"
#include "proto/autosave_policy.h"
#include "proto/link_op.h"
#include "proto/types.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app {

class CoreSwitch {
    TASTY_SEAT_RESIDENT(Main);

public:
    struct Gate {
        bool recovering = false;
        bool fabric_unconfigured = false;
        bool reboot_owed = false;
        bool reboot_failed = false;
        bool lane_drops = false;

        proto::LinkOp::TeardownPicture picture = proto::LinkOp::TeardownPicture::Leave;
    };

    struct Tally {

        infra::Tally orders_superseded{};

        infra::Tally loads_held{};
        infra::Tally loads_cancelled{};

        infra::Tally switch_belt_refusals{};

        infra::Tally switches_asked{};

        infra::Tally load_core_refusals{};

        infra::Tally programs_run{};
        infra::Tally programs_failed{};

        Error last_program_error{};
    };

    enum class Asked : std::uint8_t { Yes, Invalid, NoRoom, Refused };

    enum class Screen : std::uint8_t { Black, AsIs };

    enum class Programmed : std::uint8_t { NotNeeded, Ok, Failed };

    struct Barrier {

        enum class Opened : std::uint8_t { Acked, Expired, Wedged };
        Opened opened;
        Programmed program;
        bool driven = false;
    };

    struct BootProgram {
        Programmed program = Programmed::NotNeeded;
        bool driven = false;
        bool refused = false;
    };

    struct StepArg {
        bool loaded = false;
    };

    static constexpr std::size_t kTeardownOps = 3;
    static_assert(proto::kLinkTxCapacity >= kTeardownOps);

    [[nodiscard]] bool teardown_fits(
        bool lane_drops,
        const LinkTxChannel<SeatTag::Main>& inbox
    ) const noexcept;

    struct Wiring {
        SwitchPark& park;
        const os::IClock& clock;
        BitstreamProgrammer& programmer;
        const svc::Vfs& vfs;
    };

    explicit CoreSwitch(const Wiring& w) noexcept
        : park_(w.park),
          clock_(w.clock),
          programmer_(w.programmer),
          vfs_(w.vfs) {}

    CoreSwitch(const CoreSwitch&) = delete;
    CoreSwitch& operator=(const CoreSwitch&) = delete;

    void grant_pause(const hal::SeatPolicy& policy, xthread::PauseLatch& latch) noexcept {
        TASTY_SEAT_BODY(CoreSwitch);
        seats_[hal::row_index(policy.seat)] = GrantedSeat{
            policy.seat,
            infra::OptRef<xthread::PauseLatch>{latch},
            policy.ddr,
            policy.pause_at
        };
    }

    [[nodiscard]] infra::SeatSet served_pauses() const noexcept {
        infra::SeatSet live;
        for (const GrantedSeat& seat : seats_) {
            if (seat.granted())
                live.insert(seat.seat);
        }
        return live;
    }

    struct HeldLoad {
        UiRequest::LoadCore req{};
        CorrelationTag tag{};
    };

    [[nodiscard]] bool belt_open(
        const UiRequest::LoadCore& req,
        CorrelationTag tag,
        const Gate& gate,
        OwnerIo& io
    ) noexcept;

    [[nodiscard]] bool settle_ask(
        const UiRequest::LoadCore& req,
        CorrelationTag tag,
        Asked asked,
        OwnerIo& io
    ) noexcept;

    [[nodiscard]] bool held_ready(
        const Gate& gate,
        const LinkTxChannel<SeatTag::Main>& inbox
    ) const noexcept;

    [[nodiscard]] std::optional<HeldLoad> take_held() noexcept {
        TASTY_SEAT_BODY(CoreSwitch);
        return std::exchange(held_load_, std::nullopt);
    }

    [[nodiscard]] bool validate(const UiRequest::LoadCore& req);

    [[nodiscard]] Asked ask(
        const UiRequest::LoadCore& req,
        const Gate& gate,
        OwnerIo& io,
        Screen screen = Screen::Black
    );

    void pause_for_teardown() noexcept;

    void tear_down(
        const UiRequest::LoadCore& req,
        CorrelationTag tag,
        const Gate& gate,
        OwnerIo& io
    ) noexcept;

    void publish_no_room(CorrelationTag tag, OwnerIo& io) noexcept;

    template <class A>
    void end(A alt, OwnerIo& io) noexcept;

    bool push_last_order(OwnerIo& io) noexcept;

    [[nodiscard]] bool storage_paused() const noexcept;

    void resume_storage() noexcept;

    unsigned take_park_acks();

    [[nodiscard]] bool receipt_owed() const noexcept;

    [[nodiscard]] std::optional<Barrier> try_program(
        CoreBuilder& builder,
        bool recovering,
        OwnerIo& io
    );

    [[nodiscard]] bool refuse_in_switch(
        UiRequest::Kind kind,
        CorrelationTag tag,
        bool reboot_owed,
        OwnerIo& io
    ) noexcept;

    void order_teardown(proto::LinkOp::TeardownPicture picture, OwnerIo& io) noexcept;
    [[nodiscard]] BootProgram program_at_boot(CoreBuilder& builder);

    [[nodiscard]] Ex<hal::RbfDigest> pending_image_digest();
    [[nodiscard]] StepArg step_arg(Programmed p) const noexcept;

    [[nodiscard]] Errc refused_why() const noexcept {
        TASTY_SEAT_BODY(CoreSwitch);
        return refused_why_;
    }

    [[nodiscard]] std::optional<Errc> file_fault() const noexcept;

    [[nodiscard]] bool program_owed(bool recovering) const noexcept;

    [[nodiscard]] proto::BindGeneration bind_generation() const noexcept {
        TASTY_SEAT_BODY(CoreSwitch);
        return gen_;
    }

    [[nodiscard]] const UiRequest::LoadCore& pending() const noexcept { return pending_; }

    [[nodiscard]] CorrelationTag pending_tag() const noexcept { return pending_tag_; }

    void latch_pending(const UiRequest::LoadCore& req, CorrelationTag tag) noexcept {
        TASTY_SEAT_BODY(CoreSwitch);
        pending_ = req;
        pending_tag_ = tag;
    }

    [[nodiscard]] StepArg pending_step_arg() const noexcept { return pending_step_arg_; }

    void latch_step_arg(StepArg arg) noexcept {
        TASTY_SEAT_BODY(CoreSwitch);
        pending_step_arg_ = arg;
    }

    [[nodiscard]] bool switch_standing() const noexcept { return switch_standing_; }

    [[nodiscard]] bool switch_programmed() const noexcept { return switch_programmed_; }

    [[nodiscard]] bool last_order_owed() const noexcept { return last_order_.has_value(); }

    [[nodiscard]] bool load_held() const noexcept { return held_load_.has_value(); }

    [[nodiscard]] MglOptionsId held_options() const noexcept {
        return held_load_ ? held_load_->req.options : MglOptionsId{};
    }

    [[nodiscard]] bool receipt_held() const noexcept { return receipt_.has_value(); }

    [[nodiscard]] const os::Deadline& pause_due() const noexcept { return pause_due_; }

    [[nodiscard]] bool drop_receipt() noexcept {
        TASTY_SEAT_BODY(CoreSwitch);
        return std::exchange(receipt_, std::nullopt).has_value();
    }

    [[nodiscard]] const Tally& tally() const noexcept { return tally_; }

    [[nodiscard]] bool lease_holding() const noexcept { return lease_hold_.has_value(); }

private:
    static constexpr std::chrono::nanoseconds kPauseDeadlineNs{1'000'000'000};

    static_assert(2 * proto::kSavePauseDrain <= kPauseDeadlineNs);

    static constexpr std::chrono::nanoseconds kLeaseHoldWarnNs{1'000'000'000};

    struct LeaseHold {
        os::Deadline since;
        bool warned = false;
    };

    void pause_seats_(proto::BindGeneration gen, hal::PauseEdge edge) noexcept;
    [[nodiscard]] bool hold_on_lease_(CoreBuilder& builder, OwnerIo& io) noexcept;
    [[nodiscard]] hal::AfterBlack after_black_() const noexcept;
    void resume_seats_() noexcept;
    [[nodiscard]] bool seats_paused_(proto::BindGeneration gen) const noexcept;
    [[nodiscard]] bool mapping_owner_late_(proto::BindGeneration gen) const noexcept;

    [[nodiscard]] Ex<hal::EntryVerdict> admit_(const UiRequest::LoadCore& req);

    struct Ran {
        Programmed program = Programmed::NotNeeded;
        bool driven = false;
    };

    [[nodiscard]] Ran program_(
        const ParkReceipt& receipt,
        AllLeasesHome home,
        CoreBuilder& builder
    );
    static void publish_refusal_(
        UiRequest::Kind which,
        Errc code,
        CorrelationTag tag,
        OwnerIo& io
    ) noexcept;
    static void advise_switch_failed_(Errc code, OwnerIo& io) noexcept;

    static void advise_switch_held_(OwnerIo& io) noexcept;

    SwitchPark& park_;
    const os::IClock& clock_;
    BitstreamProgrammer& programmer_;
    const svc::Vfs& vfs_;
    Tally tally_{};
    StepArg pending_step_arg_{};
    proto::BindGeneration gen_{};
    UiRequest::LoadCore pending_{};
    CorrelationTag pending_tag_{};
    hal::EntryVerdict pending_verdict_{};
    Errc refused_why_ = Errc::core_load;
    std::optional<Errc> program_error_{};
    bool switch_standing_ = false;
    bool switch_programmed_ = false;
    std::optional<HeldLoad> held_load_{};

    struct GrantedSeat {
        SeatTag seat = SeatTag::Unbound;
        infra::OptRef<xthread::PauseLatch> latch{};
        hal::DdrMapping ddr = hal::DdrMapping::None;
        hal::PauseEdge pause_at = hal::PauseEdge::Ask;

        [[nodiscard]] bool granted() const noexcept { return latch.has_value(); }
    };

    std::array<GrantedSeat, hal::kThreadSeats> seats_{};

    std::optional<ParkReceipt> receipt_{};
    proto::BindGeneration minted_{};

    std::optional<proto::LinkOp> last_order_{};
    os::Deadline pause_due_ = os::Deadline::immediate();
    std::optional<LeaseHold> lease_hold_{};
};

inline CoreSwitch::Asked CoreSwitch::ask(
    const UiRequest::LoadCore& req,
    const Gate& gate,
    OwnerIo& io,
    Screen screen
) {
    TASTY_SEAT_BODY(CoreSwitch);

    if (!validate(req)) {

        refused_why_ = Errc::not_found;
        advise_switch_failed_(refused_why_, io);
        return Asked::Invalid;
    }

    if (req.path.empty() && gate.fabric_unconfigured) {
        refused_why_ = Errc::fpga_not_ready;
        advise_switch_failed_(refused_why_, io);
        return Asked::Invalid;
    }

    if (!teardown_fits(gate.lane_drops, io.inbox)) {
        io.tally.order_refusals.add();
        return Asked::NoRoom;
    }

    const auto verdict = admit_(req);
    if (!verdict) {
        refused_why_ = verdict.error().code;
        advise_switch_failed_(refused_why_, io);
        return Asked::Refused;
    }

    if (screen == Screen::Black && !req.path.empty())
        programmer_.blank_scanout();

    const proto::BindGeneration next = gen_.next();
    tally_.switches_asked.add();
    park_.ask(next.pause_gen());
    gen_ = next;
    pending_verdict_ = *verdict;
    program_error_.reset();
    return Asked::Yes;
}

template <class A>
inline void CoreSwitch::end(A alt, OwnerIo& io) noexcept {
    TASTY_SEAT_BODY(CoreSwitch);
    alt.tag = pending_tag_;
    lease_hold_.reset();
    last_order_ = infra::make<proto::LinkOp>(alt);

    if (!push_last_order(io))
        io.tally.order_refusals.add();
}

}
