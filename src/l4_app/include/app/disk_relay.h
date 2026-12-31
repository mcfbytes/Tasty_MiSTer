// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

#include "app/core_notice.h"
#include "app/disk_attach_seq.h"
#include "app/disk_slot.h"
#include "app/disk_turns.h"
#include "app/disk_words.h"
#include "app/path_text.h"
#include "app/round_words.h"
#include "cores/disk_port.h"
#include "cores/disk_servant.h"
#include "cores/drive_tally.h"
#include "hal/spi_transport.h"
#include "infra/affine.h"
#include "infra/byte_count.h"
#include "infra/indexed_array.h"
#include "infra/narrow_duration.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/coalesced_kick.h"
#include "infra/xthread/counter.h"
#include "infra/xthread/loan_channel.h"
#include "infra/xthread/polled.h"
#include "infra/xthread/telemetry.h"
#include "infra/xthread/park_wake.h"
#include "os/clock.h"
#include "os/raw_monotonic_clock.h"
#include "proto/disk_address.h"
#include "proto/disk_notice.h"
#include "proto/disk_poll_program.h"
#include "proto/disk_protocol_row.h"
#include "proto/disk_step_types.h"
#include "proto/link/capture_tally.h"
#include "proto/link/frame_route.h"
#include "proto/link/frame_ticket.h"
#include "proto/link/poll_frame_read.h"
#include "proto/link/spi_fio_queue.h"
#include "proto/types.h"
#include "proto/word_role.h"

namespace mister::app {

using DriveTallyCell = xthread::Telemetry<cores::DriveTally, SeatTag::Io>;

using CaptureTallyCell = xthread::Telemetry<proto::link::CaptureTally, SeatTag::Io>;

class DiskRelay final : public cores::IDiskPort {
    TASTY_SEAT_MEDIATOR(RT, Io);

public:
    using Chan = xthread::LoanChannel<DiskSlot, kDiskDepth, SeatTag::RT, SeatTag::Io>;
    using Job = Chan::Job;

    using RtKick = xthread::CoalescedKick<SeatTag::Io, SeatTag::RT>;

    static constexpr proto::FioWordCount kMaxRoundWords = std::max(
        proto::DiskAct::max_words(),
        proto::DiskPollProgram::kMaxWords
    );
    static_assert(kMaxRoundWords <= proto::link::tightest_round_budget_words());

    static constexpr proto::FioWordCount kMaxFrameWords = proto::DiskAct::max_wide_words();

    static constexpr proto::FioWordCount kImagePieceWords = infra::affine::saturating_sub(
        proto::link::tightest_round_budget_words(),
        proto::FioWordCount{1} + proto::DiskAddress::kWords
    );

    static constexpr proto::FioWordCount kIdlePassWords = proto::DiskPollProgram::kMaxWords
        + proto::DiskAct::max_signal_words();

    static_assert(
        proto::DiskPollProgram::kMaxWords + proto::DiskAct::max_signal_words() <= kMaxRoundWords
    );

    DiskRelay(
        xthread::Polled,
        const proto::DiskProtocolRow& row,
        DiskTurns& turns,
        const os::IClock& clock,
        infra::OptRef<RtKick> rt_kick = {}
    ) noexcept
        : row_(row),
          turns_(turns),
          clock_(clock),
          rt_kick_(rt_kick),
          chan_(xthread::Polled{}) {}

    DiskRelay(
        xthread::WakeRef<SeatTag::Io> io_wake,
        const proto::DiskProtocolRow& row,
        DiskTurns& turns,
        const os::IClock& clock,
        infra::OptRef<RtKick> rt_kick = {}
    ) noexcept
        : row_(row),
          turns_(turns),
          clock_(clock),
          rt_kick_(rt_kick),
          chan_(io_wake) {}

    DiskRelay(const DiskRelay&) = delete;
    DiskRelay& operator=(const DiskRelay&) = delete;

    [[nodiscard]] proto::DiskProtocol protocol() const noexcept { return row_.protocol; }

    void service_rt(proto::link::Link& link, const proto::DiskPollProgram& poll) noexcept override;

    void follow_rt() noexcept;

    [[nodiscard]] proto::FioWordCount take_round_words() noexcept;

    [[nodiscard]] bool answer_home() const noexcept {
        return chan_.returns_pending() || (held_ && due_((*held_)->act.not_before()));
    }

    void order_bind(proto::DiskUnit unit, std::string_view path) noexcept override;
    [[nodiscard]] cores::MountState bind_answer(proto::DiskUnit unit) noexcept override;
    [[nodiscard]] bool bound_read_only(proto::DiskUnit unit) const noexcept override;

    void abandon_command() noexcept override;
    void abandon_command_on(proto::DiskUnit unit) noexcept override;

    void order_notice(proto::DiskNotice kind) noexcept override;
    void order_speed(proto::DriveSpeed speed) noexcept override;
    void order_trays(proto::DiskUnits removable) noexcept override;

    [[nodiscard]] bool order_leaving() noexcept;

    [[nodiscard]] bool order_restarting() noexcept;

    [[nodiscard]] bool leaving_owed() const noexcept {
        return rt_.leaving == Leaving::Asked || (rt_.leaving == Leaving::Answered && rt_.owes);
    }

    [[nodiscard]] bool image_waits() const noexcept { return image_.has_value(); }

    void play_image(hal::ISpiTransport& port) noexcept;

    void restart_image() noexcept;

    void attach(
        DiskAttachSeq order,
        infra::OptRef<cores::IDiskServant> servant,
        infra::OptRef<DiskWords> words = {}
    ) noexcept;

    void see_played(os::RawMonotonicClock::time_point round_at) noexcept;

    void bind_frames(infra::OptRef<proto::link::FrameRoute> frames) noexcept;

    [[nodiscard]] bool settle_attach(DiskAttachSeq order) noexcept;

    void serve() noexcept;

    [[nodiscard]] bool idle() const noexcept { return chan_.outbound() == 0; }

    using Loan = Chan::Loan;
    void on(
        const DiskSlot::Ask::Bind& a,
        const RelayStamp& h,
        Loan& l,
        proto::link::Link* link
    ) noexcept;
    void on(
        const DiskSlot::Ask::Command& a,
        const RelayStamp& h,
        Loan& l,
        proto::link::Link* link
    ) noexcept;
    void on(
        const DiskSlot::Ask::Resume& a,
        const RelayStamp& h,
        Loan& l,
        proto::link::Link* link
    ) noexcept;
    void on(
        const DiskSlot::Ask::Attach& a,
        const RelayStamp& h,
        Loan& l,
        proto::link::Link* link
    ) noexcept;
    void on(
        const DiskSlot::Ask::Notice& a,
        const RelayStamp& h,
        Loan& l,
        proto::link::Link* link
    ) noexcept;
    void on(
        const DiskSlot::Ask::Speed& a,
        const RelayStamp& h,
        Loan& l,
        proto::link::Link* link
    ) noexcept;
    void on(
        const DiskSlot::Ask::Trays& a,
        const RelayStamp& h,
        Loan& l,
        proto::link::Link* link
    ) noexcept;
    void misrouted(const DiskSlot::Ask& m, Loan& l, proto::link::Link* link) noexcept;

    void on(const DiskSlot::Ask::Bind& a, const RelayStamp& h, Job& job) noexcept;
    void on(const DiskSlot::Ask::Command& a, const RelayStamp& h, Job& job) noexcept;
    void on(const DiskSlot::Ask::Resume& a, const RelayStamp& h, Job& job) noexcept;
    void on(const DiskSlot::Ask::Attach& a, const RelayStamp& h, Job& job) noexcept;
    void on(const DiskSlot::Ask::Notice& a, const RelayStamp& h, Job& job) noexcept;
    void on(const DiskSlot::Ask::Speed& a, const RelayStamp& h, Job& job) noexcept;
    void on(const DiskSlot::Ask::Trays& a, const RelayStamp& h, Job& job) noexcept;
    void misrouted(const DiskSlot::Ask& m, Job& job) noexcept;

    [[nodiscard]] bool command_open() const noexcept { return rt_.command_open; }

    [[nodiscard]] std::uint32_t polls() const noexcept { return rt_.polls.get(); }

    [[nodiscard]] std::uint32_t lent() const noexcept { return rt_.lent.get(); }

    [[nodiscard]] std::uint32_t declines() const noexcept { return rt_.declines.get(); }

    [[nodiscard]] std::uint32_t acts() const noexcept { return rt_.acts.get(); }

    [[nodiscard]] std::uint32_t stale() const noexcept { return rt_.stale.get(); }

    [[nodiscard]] infra::Tally dropped() const noexcept { return infra::Tally{rt_.dropped.get()}; }

    [[nodiscard]] std::uint32_t wire_faults() const noexcept { return rt_.wire_faults.get(); }

    [[nodiscard]] std::uint32_t abandoned() const noexcept { return rt_.abandoned.get(); }

    [[nodiscard]] infra::Tally lane_acts() const noexcept {
        return infra::Tally{rt_.lane_acts.get()};
    }

    [[nodiscard]] const xthread::Counter& polls_counter() const noexcept { return rt_.polls; }

    [[nodiscard]] const xthread::Counter& lent_counter() const noexcept { return rt_.lent; }

    [[nodiscard]] const xthread::Counter& acts_counter() const noexcept { return rt_.acts; }

    [[nodiscard]] const xthread::Counter& lane_acts_counter() const noexcept {
        return rt_.lane_acts;
    }

    [[nodiscard]] const xthread::Counter& lane_write_us_counter() const noexcept {
        return rt_.lane_write.micros;
    }

    [[nodiscard]] const xthread::Counter& lane_play_us_counter() const noexcept {
        return rt_.lane_play.micros;
    }

    [[nodiscard]] infra::Tally waited() const noexcept { return infra::Tally{rt_.waited.get()}; }

    [[nodiscard]] infra::Tally idle_passes() const noexcept {
        return infra::Tally{rt_.idle_passes.get()};
    }

    [[nodiscard]] const DriveTallyCell& drive_tally_cell() const noexcept { return drive_tally_; }

    [[nodiscard]] const CaptureTallyCell& capture_tally_cell() const noexcept {
        return capture_tally_;
    }

    [[nodiscard]] const DiskNoticeCell& notice_cell() const noexcept { return notices_; }

    [[nodiscard]] Chan::Census census() const noexcept { return chan_.census(); }

    [[nodiscard]] Chan& channel_for_test() noexcept { return chan_; }

private:
    struct Order {
        PathText path{};
        std::uint32_t seq = 0;
        std::uint32_t answered = 0;
        cores::MountState answer = cores::MountState::Pending;
        bool sent = false;
        bool read_only = false;
    };

    struct Attachment {
        infra::OptRef<cores::IDiskServant> servant{};
        DiskAttachSeq ordered{};
        DiskAttachSeq sent{};
        DiskAttachSeq home{};
        bool serves = false;
        bool owed = false;
        bool lent = false;
    };

    struct StaleLanding {
        DiskRelay& relay;

        void on(const DiskSlot::Ask::Command&, const RelayStamp& h) noexcept {
            relay.close_stale_command_(h);
        }

        void on(const DiskSlot::Ask::Resume&, const RelayStamp& h) noexcept {
            relay.close_stale_command_(h);
        }

        void on(const DiskSlot::Ask::Attach& a, const RelayStamp&) noexcept {
            relay.owe_attach_again_(a);
        }

        void misrouted(const DiskSlot::Ask&) noexcept {}
    };

    enum class Written : std::uint8_t { Whole, Staged, Unsent, Dropped, Faulted };

    enum class LaneForm : std::uint8_t { AsGiven, Piece };

    struct Unplayed {
        Chan::Loan slot;
        proto::link::FrameTicket frame{};
    };

    struct Published {
        proto::link::FrameTicket frame{};
        os::RawMonotonicClock::time_point at{};
    };

    struct SpanSum {
        TASTY_SEAT_RESIDENT(RT);
        std::chrono::nanoseconds total{};
        xthread::Counter micros{};

        void add(std::chrono::nanoseconds by) noexcept {
            total += by;
            micros.set(infra::saturated<infra::Micros32>(total).count());
        }
    };

    struct HeldImage {
        Chan::Loan slot;
        infra::ByteCount moved{};
    };

    [[nodiscard]] bool order_keep_(proto::DiskNotice which, bool keeps) noexcept;

    enum class Leaving : std::uint8_t { No, Asked, Answered };

    [[nodiscard]] bool play_piece_(hal::ISpiTransport& port, HeldImage& image) const noexcept;
    void return_played_() noexcept;

    void land_next_(proto::link::Link* link) noexcept;

    void resume_(Chan::Loan&& l) noexcept;

    void land_(Chan::Loan&& l, proto::link::Link* link) noexcept;
    [[nodiscard]] Written write_(
        proto::link::Link& link,
        const proto::DiskAct& a,
        std::span<std::byte> bytes
    ) noexcept;

    [[nodiscard]] std::optional<LaneForm> lane_form_(const proto::DiskAct& a) const noexcept;

    [[nodiscard]] bool lane_open_(const proto::DiskLaneAct& lane) const noexcept;
    [[nodiscard]] bool shows_(proto::LaneNeed need, proto::LinkSel select) const noexcept;

    [[nodiscard]] bool ring_plays_() const noexcept { return rt_.frames && !rt_.frames->drained(); }

    [[nodiscard]] bool joins_(const proto::DiskAct& a) const noexcept;
    [[nodiscard]] Written write_lane_(
        LaneForm form,
        const proto::DiskAct& a,
        std::span<const std::byte> bytes
    ) noexcept;

    void published_(os::RawMonotonicClock::time_point begun) noexcept;

    [[nodiscard]] Written write_capture_(const proto::DiskAct& a) noexcept;

    void write_standing_(proto::link::Link& link) noexcept;

    [[nodiscard]] bool due_(proto::DiskAct::NotBefore at) const noexcept;

    [[nodiscard]] bool turn_due_() const noexcept { return rt_.turn_at && due_(*rt_.turn_at); }

    [[nodiscard]] bool framing_fits_(const proto::DiskAct& a) const noexcept;

    [[nodiscard]] bool send_orders_() noexcept;

    [[nodiscard]] bool send_order_(proto::DiskUnit unit) noexcept;
    [[nodiscard]] bool send_attach_() noexcept;

    [[nodiscard]] bool send_notices_() noexcept;
    [[nodiscard]] bool send_speed_() noexcept;
    [[nodiscard]] bool send_trays_() noexcept;

    [[nodiscard]] static bool runs_(
        std::span<const proto::DiskPollStep> steps,
        proto::DiskStepIndex at,
        proto::ReplyWord asked
    ) noexcept;

    static void keep_window_(
        proto::user_io::PollFrame& block,
        const proto::DiskPollStep& step,
        const proto::user_io::PollFrame& window
    ) noexcept;

    [[nodiscard]] bool poll_(proto::link::Link& link, const proto::DiskPollProgram& poll) noexcept;

    [[nodiscard]] std::span<const proto::DiskPollStep> form_(
        const proto::DiskPollProgram& poll
    ) const noexcept;

    [[nodiscard]] proto::link::PollFrameRead read_step_(
        proto::link::Link& link,
        const proto::DiskPollStep& step,
        std::optional<proto::ReplyWord> last_seen
    ) noexcept;

    [[nodiscard]] infra::OptRef<RtWord> word_(proto::WordUse use) const noexcept;
    void act_(const RelayStamp& h, Loan& l, proto::link::Link* link) noexcept;
    void close_command_() noexcept;
    void close_stale_command_(const RelayStamp& h) noexcept;

    void owe_attach_again_(const DiskSlot::Ask::Attach& a) noexcept;

    [[nodiscard]] infra::OptRef<Order> order_of_(proto::DiskUnit unit) noexcept;

    [[nodiscard]] bool serve_one_() noexcept;

    [[nodiscard]] bool buys_round_(const DiskSlot& answered) const noexcept;

    [[nodiscard]] bool serves_(const RelayStamp& h) const noexcept;

    struct Rt {
        RelayStamp stamp{CoreGen{1}, ActEpoch{1}};
        bool command_open = false;
        std::optional<proto::DiskUnit> open_unit{};

        std::optional<proto::ReplyWord> last_seen{};

        proto::DiskAct standing{};
        Attachment attach{};

        proto::DiskNotices notices{};
        std::optional<proto::DriveSpeed> speed{};
        std::optional<proto::DiskUnits> trays{};
        Leaving leaving = Leaving::No;
        bool owes = false;
        std::optional<proto::DiskAct::NotBefore> turn_at{};
        infra::IndexedArray<Order, proto::DiskUnits::kSize, proto::DiskUnit> orders{};

        RoundWords round_words{};

        infra::OptRef<DiskWords> words{};
        infra::OptRef<proto::link::FrameRoute> frames{};
        xthread::Counter polls{}, lent{}, declines{}, acts{}, stale{}, dropped{}, wire_faults{},
            abandoned{}, lane_acts{}, waited{}, idle_passes{};
        std::optional<Published> published{};
        SpanSum lane_write{};
        SpanSum lane_play{};
    };

    struct Io {
        infra::OptRef<cores::IDiskServant> servant{};
        RelayStamp served{};
    };

    const proto::DiskProtocolRow& row_;
    DiskTurns& turns_;
    const os::IClock& clock_;
    infra::OptRef<RtKick> rt_kick_{};
    Rt rt_{};
    Io io_{};
    DriveTallyCell drive_tally_{};
    CaptureTallyCell capture_tally_{};
    DiskNoticeCell notices_{};
    ServantNoticeRecord notice_record_{};
    Chan chan_;

    std::optional<Chan::Loan> held_{};
    std::optional<Unplayed> unplayed_{};
    std::optional<HeldImage> image_{};
};

}
