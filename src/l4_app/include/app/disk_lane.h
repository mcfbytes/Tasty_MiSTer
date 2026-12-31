// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <type_traits>

#include "app/disk_lane_grant.h"
#include "app/disk_lane_route.h"
#include "app/disk_pages.h"
#include "app/evt_pump.h"
#include "app/evt_taker.h"
#include "app/grant_endpoint.h"
#include "app/save_slot_blocks.h"
#include "hal/ocram.h"
#include "hal/ocram_disk_arg.h"
#include "hal/ocram_lane_tag.h"
#include "infra/byte_count.h"
#include "infra/indexed_array.h"
#include "infra/niche.h"
#include "infra/opt_ref.h"
#include "infra/park_timeout.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/seat_owner_io.h"
#include "os/clock.h"
#include "os/deadline.h"
#include "os/raw_monotonic_clock.h"
#include "proto/block_dir.h"
#include "proto/block_geometry.h"
#include "proto/build_generation.h"
#include "proto/door_gen.h"
#include "proto/slot_door.h"
#include "proto/slot_floors.h"
#include "proto/staged_request.h"
#include "proto/track_shape.h"
#include "proto/types.h"
#include "svc/save_files_on_io.h"

namespace mister::app {

class DiskLane final : public GrantEndpoint<DiskLaneGrant, DiskLaneRoute, seat_owner::Io>,
                       private IEvtTaker {
    TASTY_SEAT_RESIDENT(Io);
    static_assert(
        seat_owner::Io::kSeatDecl == kSeatDecl,
        "the base's owner tag and this lane's declaration must agree"
    );

public:
    static constexpr std::chrono::microseconds kCoreEnds{100};

    static constexpr std::chrono::milliseconds kNoSegment{10};

    static constexpr std::chrono::milliseconds kNoProgress{100};

    static constexpr std::chrono::milliseconds kLateFiller{250};

    static constexpr infra::ParkTimeout kOpenPoll{1};

    static constexpr hal::ocram::Words kFirstSegment{128};
    static constexpr hal::ocram::Words kSegment{512};

    struct Wiring {
        const DiskLaneGrantCell& grant;
        DiskLaneRouteCell& route;
        DiskLaneLeaseCell& lease;
        EvtPump& pump;
        proto::SlotFloors& floors;
        const os::IClock& clock;
    };

    explicit DiskLane(Wiring w) noexcept;

    void serve(infra::OptRef<const svc::ISaveFilesOnIo> saves) noexcept;

    [[nodiscard]] bool idle() const noexcept;
    [[nodiscard]] bool quiescent() const noexcept;
    [[nodiscard]] bool may_stop() const noexcept;
    [[nodiscard]] infra::ParkTimeout poll_period() const noexcept;

    void on_pause() noexcept;
    void on_resume() noexcept;
    void on_stop() noexcept;

    [[nodiscard]] const DiskLaneRoute& route() const noexcept { return tally_; }

private:
    using Base = GrantEndpoint<DiskLaneGrant, DiskLaneRoute, seat_owner::Io>;
    using Writer = hal::ocram::RingWriter<seat_owner::Io>;
    using Save = svc::ISaveFilesOnIo::Save;
    using TimePoint = os::RawMonotonicClock::time_point;
    static_assert(
        std::is_same_v<DiskLaneLeaseCell, Base::LeaseCell>,
        "the route's lease cell is the base's lease cell"
    );

    enum class Phase : std::uint8_t { Idle, Reading, Writing, Storing, Settling };

    enum class Answer : std::uint8_t { Skip, Late, Filler, Drop, Serve };

    struct Asked {
        hal::ocram::LaneTag tag{};
        proto::SdStatusWord word{};
        proto::Lba lba{};
        TimePoint at{};
    };

    struct Transfer {
        Asked asked{};
        proto::SlotDoor door{};
        proto::StagedRequest ask{};
        proto::WindowPolicy policy = proto::WindowPolicy::Image;
        std::optional<proto::TrackShape::Ask> track{};
        proto::BlockDir dir = proto::BlockDir::Read;
        bool drop = false;
        bool begun = false;
        bool wrong = false;
        DiskPages::Part out{};
        hal::ocram::Words total{};
        hal::ocram::Words moved{};

        [[nodiscard]] proto::SlotIndex slot() const noexcept { return asked.word.slot(); }

        [[nodiscard]] infra::ByteCount bytes() const noexcept;
    };

    struct Ahead {
        DiskPages::Key key{};
        proto::Lba base{};
        proto::BlockSize size{};
    };

    struct LateWait {
        proto::DoorGen gen{};
        infra::Niche<os::Deadline> due{};
    };

    [[nodiscard]] bool accepts_hook_(const DiskLaneGrant& g) const noexcept override;
    void prepare_hook_(const DiskLaneGrant& g) noexcept override;
    [[nodiscard]] bool arm_hook_(const DiskLaneGrant& g) noexcept override;
    void bind_hook_(const DiskLaneGrant& g) noexcept override;

    void bound_hook_() noexcept override {}

    void answer_hook_(proto::BuildGeneration gen) noexcept override;
    void unbind_hook_() noexcept override;

    void pass_(infra::OptRef<const svc::ISaveFilesOnIo> saves) noexcept;

    void leave_() noexcept;

    void serve_bound_() noexcept override {}

    [[nodiscard]] bool idle_bound_hook_() const noexcept override;

    [[nodiscard]] EvtTake take_record(
        const EvtRecord& rec,
        const EvtReader& ring
    ) noexcept override;

    [[nodiscard]] bool holds_ring() const noexcept override;
    [[nodiscard]] EvtTake take_request_(
        hal::ocram::LaneTag tag,
        const EvtRecord& rec,
        const EvtReader& ring
    ) noexcept;
    void take_segment_(
        hal::ocram::DiskArg arg,
        const EvtRecord& rec,
        const EvtReader& ring
    ) noexcept;

    [[nodiscard]] static Answer answer_for_(
        const proto::SlotDoor& door,
        proto::WindowPolicy policy,
        proto::BlockDir dir,
        bool ours
    ) noexcept;

    [[nodiscard]] Answer late_answer_(proto::SlotIndex slot, proto::DoorGen gen) noexcept;
    void answer_(infra::OptRef<const svc::ISaveFilesOnIo> saves) noexcept;
    void skip_() noexcept;
    void open_read_(const svc::ISaveFilesOnIo& saves, const Save& save, Answer how) noexcept;
    void open_write_() noexcept;
    void begin_(Phase phase, proto::SlotFloors::Use use) noexcept;

    void fill_(const svc::ISaveFilesOnIo& saves, const Save& save) noexcept;
    void fill_image_(const svc::ISaveFilesOnIo& saves) noexcept;
    void send_() noexcept;
    [[nodiscard]] std::span<const std::uint32_t> pack_(hal::ocram::Words n) noexcept;
    void store_(infra::OptRef<const svc::ISaveFilesOnIo> saves) noexcept;
    void store_in_(const svc::ISaveFilesOnIo& saves, svc::IStorageBackend& file) noexcept;
    void read_ahead_(const svc::ISaveFilesOnIo& saves) noexcept;

    [[nodiscard]] bool progress_(bool read) noexcept;

    [[nodiscard]] bool stands_() noexcept;

    [[nodiscard]] bool work_open_() const noexcept;
    void withdraw_() noexcept;
    void put_back_() noexcept;
    void finish_() noexcept;
    void close_() noexcept;

    void lose_() noexcept;

    void touch_() noexcept { touched_ = w_.clock.now(); }

    void note_wait_() noexcept;
    void note_hold_() noexcept;

    Wiring w_;
    SaveSlotBlocks blocks_;
    std::optional<Writer> writer_{};
    hal::ocram::Nonce nonce_{};
    Phase phase_ = Phase::Idle;
    std::optional<Asked> asked_{};
    std::optional<hal::ocram::LaneTag> last_{};
    Transfer cur_{};
    std::optional<Ahead> ahead_{};
    infra::IndexedArray<LateWait, proto::kBlockSlots, proto::SlotIndex> late_{};
    hal::ocram::RingIndex tail_seen_{};
    TimePoint touched_{};
    infra::Niche<os::Deadline> due_{};
    std::optional<TimePoint> behind_since_{};
    std::optional<TimePoint> held_since_{};
    bool leaving_ = false;
    bool no_room_ = false;
    bool write_ended_ = false;
    DiskPages pages_;
    std::array<std::uint32_t, kSegment.size()> words_{};
};

}
