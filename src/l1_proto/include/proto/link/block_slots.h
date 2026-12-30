// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "infra/error.h"
#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/prelude.h"
#include "infra/xthread/wake_flag.h"
#include "os/clock.h"
#include "hal/spi_transport.h"
#include "proto/block_backing.h"
#include "proto/block_geometry.h"
#include "proto/block_roles.h"
#include "proto/block_rule.h"
#include "proto/block_server.h"
#include "proto/build_generation.h"
#include "proto/image_source.h"
#include "proto/save_slot_rule.h"
#include "proto/late_answers.h"
#include "proto/slot_attributes.h"
#include "proto/slot_door.h"
#include "proto/slot_desk.h"
#include "proto/slot_serving.h"
#include "proto/link/slot_record.h"
#include "proto/link/spi_block_poll.h"
#include "proto/storage_channel.h"
#include "proto/storage_completion.h"
#include "proto/track_shape.h"
#include "proto/types.h"

namespace mister::proto::link {

class BlockSlots {
    TASTY_SEAT_RESIDENT(RT);

public:
    struct Wiring {
        infra::OptRef<const os::IClock> clock{};

        infra::OptRef<IStorageChannel> channel{};

        infra::OptRef<xthread::WakeFlag> activity{};

        infra::OptRef<SlotDesk> doors{};
    };

    explicit BlockSlots(Wiring w) noexcept;

    BlockSlots(const BlockSlots&) = delete;
    BlockSlots& operator=(const BlockSlots&) = delete;

    static constexpr std::chrono::nanoseconds kAnswerDeadlineNs{250'000'000};
    static constexpr std::chrono::nanoseconds kPrefetchDeadlineNs{1'000'000'000};
    static constexpr std::chrono::nanoseconds kStagingDeadlineNs{1'000'000'000};

    static constexpr std::chrono::nanoseconds kLateAnswerNs{4'000'000};

    using Slot = SlotRecord::Slot;

    struct Diagnostics {
        infra::Tally unencodable_announce{};
        infra::Tally blank_filled{};
        infra::Tally write_failures{};
        Error last_write_fault{};
        Error last_fetch_fault{};
        infra::Tally discarded_writes{};
        infra::Tally deferred_passes{};

        infra::Tally blocks_served{};
        infra::Tally answer_expiries{};
        infra::Tally prefetch_expiries{};
        infra::Tally staging_expiries{};
        infra::Tally stale_completions{};
        infra::Tally rearmed_substitutes{};
        infra::Tally late_answers{};
    };

    enum class Pass : std::uint8_t { Answered, Deferred };

    void bind_server(SlotIndex slot, SlotServer server, BlockRule rule = {}) noexcept {
        if (!slot.below<kBlockSlots>())
            return;
        end_window_(slot);
        serving_[slot] = SlotServing{.server = server, .rule = rule};
    }

    [[nodiscard]] SlotServer server(SlotIndex slot) const noexcept {
        return slot_server_of(serving_, slot);
    }

    [[nodiscard]] BlockRule block_rule(SlotIndex slot) const noexcept {
        return block_rule_of(serving_, slot);
    }

    [[nodiscard]] Ex<void> mount(
        hal::ISpiTransport& link,
        SlotIndex slot,
        FileSize size_bytes,
        PathId path_id,
        SlotAttributes attr
    );
    [[nodiscard]] Ex<void> unmount(hal::ISpiTransport& link, SlotIndex slot);

    [[nodiscard]] Ex<void> announce_bare(hal::ISpiTransport& link, SlotIndex slot);

    [[nodiscard]] Ex<void> install_disc(SlotIndex slot, FileSize size_bytes, SlotAttributes attr);

    void change_disc(SlotIndex slot) noexcept;

    [[nodiscard]] Ex<bool> answer_read(
        hal::ISpiTransport& link,
        SlotIndex slot,
        Lba lba,
        std::uint32_t nbytes,
        SectorAck ack
    );

    [[nodiscard]] Ex<Pass> serve(
        hal::ISpiTransport& link,
        const SpiBlockPoll::Decode& d,
        IBlockRoles& roles
    );

    [[nodiscard]] Ex<SpiBlockPoll::Decode> poll_block(
        hal::ISpiTransport& link,
        std::optional<SdStatusWord> known = std::nullopt
    );

    unsigned install_completions(IBlockRoles& roles) noexcept;

    [[nodiscard]] Ex<void> submit_attach(SlotIndex slot, MountClass mount, ImageTag tag) noexcept;
    [[nodiscard]] Ex<void> submit_detach(SlotIndex slot, ImageTag tag) noexcept;
    [[nodiscard]] bool slot_busy(SlotIndex slot) const noexcept;

    const Slot& slot(SlotIndex i) const;

    void bind_doors(BuildGeneration session) noexcept;

    [[nodiscard]] bool doors_bound() const noexcept { return doors_ && doors_->bound(); }

    [[nodiscard]] bool quiet(BlockSlotMask slots) noexcept;

    void show_doors(IBlockRoles& roles, BlockSlotMask moving) noexcept;

    [[nodiscard]] FileSize read_run(SlotIndex slot) noexcept;

    [[nodiscard]] infra::Tally door_expiries() const noexcept {
        return doors_ ? doors_->expiries() : infra::Tally{};
    }

    [[nodiscard]] infra::Tally open_door_moves() const noexcept {
        return doors_ ? doors_->open_moves() : infra::Tally{};
    }

    void reset_all() noexcept;

    void on(
        const StorageCompletion::Fetch& a,
        const StorageCompletion::Head& h,
        IBlockRoles& roles
    ) noexcept;
    void on(
        const StorageCompletion::ReadAhead& a,
        const StorageCompletion::Head& h,
        IBlockRoles& roles
    ) noexcept;
    void on(
        const StorageCompletion::Write& a,
        const StorageCompletion::Head& h,
        IBlockRoles& roles
    ) noexcept;
    void on(
        const StorageCompletion::Create& a,
        const StorageCompletion::Head& h,
        IBlockRoles& roles
    ) noexcept;
    void on(
        const StorageCompletion::Flush& a,
        const StorageCompletion::Head& h,
        IBlockRoles& roles
    ) noexcept;
    void on(
        const StorageCompletion::Attach& a,
        const StorageCompletion::Head& h,
        IBlockRoles& roles
    ) noexcept;
    void on(
        const StorageCompletion::Detach& a,
        const StorageCompletion::Head& h,
        IBlockRoles& roles
    ) noexcept;
    void misrouted(const StorageCompletion& c, IBlockRoles& roles) noexcept;

    const Diagnostics& diagnostics() const noexcept { return diag_; }

    [[nodiscard]] LateAnswers take_late_answers() noexcept {
        const LateAnswers v{.count = diag_.late_answers, .max_us = late_max_us_};
        late_max_us_ = 0;
        return v;
    }

    SpiBlockPoll& block_poll() noexcept { return block_poll_; }

    [[nodiscard]] const SpiBlockPoll& block_poll() const noexcept { return block_poll_; }

private:
    friend struct BlockSlotsTestAccess;

    enum class Gate : std::uint8_t { Open, Defer, Substitute };

    [[nodiscard]] Gate gate_(SlotIndex slot, os::RawMonotonicClock::time_point now) noexcept;

    enum class Hand : std::uint8_t { Data, Ctl };

    void expire_(SlotIndex slot, Hand hand) noexcept;

    void drop_(SlotIndex slot) noexcept;

    [[nodiscard]] SlotDoor door_of_(SlotIndex slot, IBlockRoles& roles) const noexcept;

    void end_window_(SlotIndex slot) noexcept;

    enum class BlankPage : std::uint8_t { None, Zeros, Ones, Rendered };

    [[nodiscard]] BlankPage substitute_(SlotIndex slot, Lba lba, const BlockBacking& backing);
    [[nodiscard]] std::span<const std::uint8_t> blank_bytes_(BlankPage page) const noexcept;

    [[nodiscard]] std::optional<StorageSeq> submit_(const StorageRequest& r) noexcept;

    [[nodiscard]] Ex<void> announce(
        hal::ISpiTransport& link,
        SlotIndex slot,
        FileSize size_bytes,
        bool writable
    );

    struct MountSizes {
        FileSize file_bytes{};
        FileSize size_bytes{};
        FileSize announced{};
    };

    void mount_row_(
        SlotIndex slot,
        const SlotAttributes& attr,
        MountSizes sizes,
        PathId path_id
    ) noexcept;

    void empty_row_(SlotIndex slot) noexcept;

    [[nodiscard]] Ex<Pass> serve_read(
        hal::ISpiTransport& link,
        const SdRequest& req,
        BlockSize block_size,
        SectorAck ack,
        const BlockBacking& backing,
        WindowPolicy policy
    );
    [[nodiscard]] Ex<Pass> serve_write(
        hal::ISpiTransport& link,
        const SdRequest& req,
        BlockSize block_size,
        SectorAck ack,
        const BlockBacking& backing,
        WindowPolicy policy
    );

    [[nodiscard]] Ex<Pass> serve_track_read_(
        hal::ISpiTransport& link,
        const SdRequest& req,
        const TrackShape::Ask& ask,
        SectorAck ack,
        const BlockBacking& backing
    );
    [[nodiscard]] Ex<Pass> serve_track_write_(
        hal::ISpiTransport& link,
        const SdRequest& req,
        const TrackShape::Ask& ask,
        SectorAck ack,
        const BlockBacking& backing
    );

    [[nodiscard]] Ex<void> drain_write_(
        hal::ISpiTransport& link,
        SlotIndex slot,
        infra::ByteCount payload,
        SectorAck ack
    );

    struct ReadPass {
        hal::ISpiTransport& link;
        SlotIndex slot;
        Lba lba;
        BlockCount blks;
        BlockSize block_size;
        FileSize nbytes;
        SectorAck ack;
        const BlockBacking& backing;
        WindowPolicy policy;
    };

    [[nodiscard]] Ex<Pass> answer_read_image_(const ReadPass& p, const ResidentWindow::Hit& image);

    [[nodiscard]] Ex<Pass> answer_read_changing_(
        const ReadPass& p,
        os::RawMonotonicClock::time_point now
    );

    [[nodiscard]] Ex<Pass> answer_read_overdue_(
        const ReadPass& p,
        os::RawMonotonicClock::time_point now
    );

    [[nodiscard]] Ex<Pass> answer_read_substitute_(const ReadPass& p, bool rearmed);

    [[nodiscard]] static Ex<void> emit_read_data_phase_(
        hal::ISpiTransport& link,
        SlotIndex slot,
        std::span<const std::uint8_t> bytes,
        FileSize nbytes,
        SectorAck ack
    );

    [[nodiscard]] bool submit_fetch(
        SlotIndex slot,
        Lba base,
        BlockSize block_size,
        bool answer_owed,
        const BlockBacking& backing,
        WindowPolicy policy
    ) noexcept;
    [[nodiscard]] bool submit_create(
        SlotIndex slot,
        std::uint32_t len,
        const BlockBacking& backing
    ) noexcept;
    [[nodiscard]] bool submit_write(
        SlotIndex slot,
        const SaveSlotRule::Write& w,
        const BlockBacking& backing,
        WindowPolicy policy
    ) noexcept;
    [[nodiscard]] bool submit_track_fetch_(
        SlotIndex slot,
        const TrackShape::Ask& ask,
        const BlockBacking& backing
    ) noexcept;
    [[nodiscard]] bool submit_track_write_(
        SlotIndex slot,
        const TrackShape::Ask& ask,
        const BlockBacking& backing
    ) noexcept;

    void credit_data_(
        SlotIndex slot,
        StorageRequest::Kind kind,
        WindowPolicy policy = WindowPolicy::Image
    ) noexcept;

    void note_read_(const SdRequest& req, BlockSize block_size) noexcept;
    [[nodiscard]] Ex<StorageSeq> submit_lifecycle_(
        SlotIndex slot,
        const StorageRequest& r
    ) noexcept;
    [[nodiscard]] StorageRequest::Head request_head_(SlotIndex slot, ImageTag tag) const noexcept;

    [[nodiscard]] static ImageTag tag_of_(SlotIndex slot, const BlockBacking& backing) noexcept;
    [[nodiscard]] std::optional<SlotIndex> slot_of_(const StorageCompletion::Head& h) noexcept;
    [[nodiscard]] os::RawMonotonicClock::time_point now_at_() const noexcept;
    void invalidate_all() noexcept;

    [[nodiscard]] BlockBacking backing_(IBlockRoles& roles, SlotIndex slot) const noexcept {
        if (!slot.below<kBlockSlots>())
            return {};
        return roles.resolve(slot_server_of(serving_, slot));
    }

    infra::IndexedArray<SlotRecord, kBlockSlots, SlotIndex> records_{};

    SlotServings serving_{};
    std::uint32_t late_max_us_ = 0;
    void note_answer_wait_(std::chrono::nanoseconds waited) noexcept;

    infra::OptRef<IStorageChannel> chan_;
    infra::OptRef<const os::IClock> clock_;
    StorageSeq next_seq_{1};

    enum : std::size_t { kBlankPageAlign = 64 };

    alignas(kBlankPageAlign) std::array<std::uint8_t, kBlockStagingBytes> blank_page_{};
    SpiBlockPoll block_poll_{};
    Diagnostics diag_{};
    infra::OptRef<xthread::WakeFlag> activity_{};
    infra::OptRef<SlotDesk> doors_{};
};

}
