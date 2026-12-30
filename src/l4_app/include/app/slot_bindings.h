// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string_view>

#include "app/cheat_apply.h"
#include "app/core_block_roles.h"
#include "app/core_option_cells.h"
#include "app/event.h"
#include "app/interned_file.h"
#include "app/link_encoder.h"
#include "app/link_op_ctx.h"
#include "app/link_op_dispatch.h"
#include "app/link_rx_channel.h"
#include "app/link_tx_reader.h"
#include "app/log_clock.h"
#include "app/mount_ctx.h"
#include "app/mount_status_cell.h"
#include "app/owed_mount.h"
#include "app/owed_save_bind.h"
#include "app/owed_save_load.h"
#include "app/save_extent_cell.h"
#include "app/save_image_source.h"
#include "app/save_load_cell.h"
#include "app/session_bindings.h"
#include "app/session_machine.h"
#include "app/session_tally.h"
#include "app/types.h"
#include "cores/core.h"
#include "cores/mounted_path.h"
#include "cores/save_channel.h"
#include "cores/slot_mount.h"
#include "cores/staging_core.h"
#include "hal/spi_transport.h"
#include "infra/error.h"
#include "app/log_lane.h"
#include "app/log_rec.h"
#include "infra/message_sum.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/wake_flag.h"
#include "os/clock.h"
#include "os/deadline.h"
#include "proto/block_geometry.h"
#include "proto/link/block_slots.h"
#include "proto/link/disc_announce.h"
#include "proto/link/download_session.h"
#include "proto/image_bracket.h"
#include "proto/image_source.h"
#include "proto/link_op.h"
#include "proto/slot_attributes.h"
#include "proto/slot_desk.h"
#include "proto/link/spi_frame.h"
#include "proto/link/wire.h"
#include "proto/storage_channel.h"
#include "proto/types.h"
#include "svc/disc/prefetch_park.h"
#include "svc/file_slot_backend.h"
#include "svc/storage_lifecycle.h"
#include "svc/types.h"
#include "svc/vfs.h"

namespace mister::proto::link {
class SpiBlockDecoder;
}

namespace mister::app {

class SlotBindings {
    TASTY_SEAT_RESIDENT(RT);

public:
    struct Tally {

        std::uint32_t stage_refusals = 0;

        std::uint32_t save_mount_collisions = 0;

        std::uint32_t channel_release_refusals = 0;

        std::uint32_t prefetch_park_timeouts = 0;

        std::uint32_t prefetch_park_deferrals = 0;
    };

    struct Wiring {
        const os::IClock& clock;
        ICheatApply& cheats;
        LinkRxChannel<SeatTag::Main>& link_rx;
        infra::ErrorSite advise_site;
        LogLane& log_lane;
        svc::SaveSlotBackends& save_backends;

        infra::OptRef<const svc::Vfs> vfs{};
        svc::IStorageLifecycle& storage_life;
        svc::IStorageBackend& disc_backend;
        svc::disc::PrefetchParkAsker& prefetch;

        infra::OptRef<proto::IStorageChannel> storage_channel{};

        infra::OptRef<proto::SlotDesk> slot_desk{};

        infra::OptRef<xthread::WakeFlag> disk_activity{};

        MountStatusCell& mount_status_cell;
        SaveExtentCell& save_extent_cell;
        SaveLoadCell& save_load_cell;
    };

    explicit SlotBindings(const Wiring& g) noexcept;

    SlotBindings(const SlotBindings&) = delete;
    SlotBindings& operator=(const SlotBindings&) = delete;

    [[nodiscard]] proto::link::BlockSlots& slots() noexcept { return slots_; }

    [[nodiscard]] const proto::link::BlockSlots& slots() const noexcept { return slots_; }

    [[nodiscard]] const SaveImageSource& save_source() const noexcept { return *save_src_; }

    [[nodiscard]] const MountStatusCell& mount_status_cell() const noexcept {
        return mount_status_cell_;
    }

    [[nodiscard]] const SaveExtentCell& save_extent_cell() const noexcept {
        return save_extent_cell_;
    }

    [[nodiscard]] proto::BlockSlotMask channel_borrows() const noexcept { return channel_borrows_; }

    [[nodiscard]] const Tally& tally() const noexcept { return tally_; }

    [[nodiscard]] svc::Generation save_bracket_gen() const noexcept { return save_bracket_gen_; }

    using Result = ILinkEncoder::Outcome;
    Result on(const proto::LinkOp::BindSlot& a, const LinkOpCtx& ctx, const MountCtx& mx) noexcept;
    Result on(const proto::LinkOp::BindMount& a, const LinkOpCtx& ctx, const MountCtx& mx) noexcept;
    Result on(
        const proto::LinkOp::StageMount& a,
        const LinkOpCtx& ctx,
        const MountCtx& mx
    ) noexcept;
    Result on(
        const proto::LinkOp::AnnounceMount& a,
        const LinkOpCtx& ctx,
        const MountCtx& mx
    ) noexcept;
    Result on(
        const proto::LinkOp::StageCheats& a,
        const LinkOpCtx& ctx,
        const MountCtx& mx
    ) noexcept;
    Result on(
        const proto::LinkOp::AttachSave& a,
        const LinkOpCtx& ctx,
        const MountCtx& mx
    ) noexcept;
    Result on(
        const proto::LinkOp::DetachSave& a,
        const LinkOpCtx& ctx,
        const MountCtx& mx
    ) noexcept;
    Result misrouted(const proto::LinkOp& op, const LinkOpCtx& ctx, const MountCtx& mx) noexcept;

    void mount_save_channel(
        hal::ISpiTransport& link,
        cores::ISaveChannel& channel,
        proto::BlockSlotMask poisoned,
        bool remounts_saves,
        SessionTally& tally
    );

    [[nodiscard]] CoreBlockRoles block_roles(infra::OptRef<cores::Core> core) noexcept;

    void install_completions(infra::OptRef<cores::Core> core) noexcept;

    void settle(infra::OptRef<cores::Core> core, const MountCtx& mx) noexcept;

    void show_doors(infra::OptRef<cores::Core> core) noexcept;

    void settle_slot_mount(infra::OptRef<cores::Core> core, const MountCtx& mx) noexcept;

    void drop_bindings() noexcept;

    void note_drop_park(const MountCtx& mx) noexcept;

    void forget_channel_borrows() noexcept;

    void bind_core_roles(infra::OptRef<cores::Core> core) noexcept;

    [[nodiscard]] Ex<void> apply_bind_slot(
        hal::ISpiTransport& link,
        proto::SlotIndex slot,
        proto::LinkOp::SlotBind kind,
        proto::FileSize size,
        proto::PathId path_id,
        infra::OptRef<cores::Core> core
    );

private:
    friend struct SlotBindingsTestAccess;

    static constexpr std::chrono::milliseconds kQuiesceBudget{250};

    static constexpr unsigned kOffSlot = SaveImageSource::kSlots;

    [[nodiscard]] OwedSaveBind& owed_of_(proto::SlotIndex slot) noexcept;

    enum class SaveBind : std::uint8_t { Ready, Waiting, Declined };

    [[nodiscard]] const os::IClock& clock() const noexcept { return clock_; }

    [[nodiscard]] infra::OptRef<proto::IImageSource> session_source_() noexcept;

    [[nodiscard]] infra::OptRef<proto::IImageSource> descriptor_of_(
        proto::SlotIndex slot,
        infra::OptRef<cores::Core> core
    ) noexcept;
    [[nodiscard]] proto::SlotAttributes attributes_of_(
        proto::SlotIndex slot,
        infra::OptRef<cores::Core> core
    ) noexcept;
    void unmount_save_channel(hal::ISpiTransport& link);

    void release_channel_slots_(proto::BlockSlotMask mask, proto::BlockSlotMask kept) noexcept;

    void release_channel_slot_(proto::SlotIndex si) noexcept;

    void begin_detach_(proto::SlotIndex slot) noexcept;
    void release_save_slots_() noexcept;
    [[nodiscard]] Ex<SaveBind> bind_save_(
        proto::SlotIndex slot,
        std::string_view path,
        bool manual,
        infra::OptRef<cores::Core> core
    );
    [[nodiscard]] proto::FileSize save_extent_of_(proto::SlotIndex slot) const noexcept;

    [[nodiscard]] Ex<void> apply_bind_slot_(
        hal::ISpiTransport& link,
        proto::SlotIndex slot,
        proto::LinkOp::SlotBind kind,
        proto::FileSize size,
        proto::PathId path_id,
        proto::SlotAttributes attr
    );

    [[nodiscard]] Ex<void> announce_disc_(
        hal::ISpiTransport& link,
        proto::SlotIndex slot,
        proto::FileSize size,
        proto::SlotAttributes attr
    );

    [[nodiscard]] cores::MountStatus mount_body_(infra::OptRef<cores::Core> core) noexcept;
    [[nodiscard]] static cores::SaveExtent save_body_(
        proto::FileSize size_bytes,
        bool exists = false
    ) noexcept;

    [[nodiscard]] ILinkEncoder::Outcome bind_slot_(
        const proto::LinkOp::BindSlot& a,
        const LinkOpCtx& ctx,
        const MountCtx& mx
    ) noexcept;

    void owe_save_load_(
        const proto::LinkOp::BindSlot& a,
        ILinkEncoder::Outcome bound,
        infra::OptRef<cores::Core> core
    ) noexcept;

    [[nodiscard]] ILinkEncoder::Outcome perform_bound_mount_(
        const proto::LinkOp::BindMount& bm,
        const std::optional<SessionBindings::Mount>& image,
        infra::OptRef<cores::Core> core,
        const MountCtx& mx
    );

    [[nodiscard]] ILinkEncoder::Outcome owed_save_bind_(
        bool attach,
        proto::SlotIndex slot,
        proto::ActKey act,
        proto::FileId path,
        bool manual,
        const ILinkTxReader& inbox,
        infra::OptRef<cores::Core> core
    ) noexcept;

    void settle_save_binds_(infra::OptRef<cores::Core> core) noexcept;

    void tell_save_refusals_(infra::OptRef<cores::Core> core, const MountCtx& mx) noexcept;
    void settle_save_load_() noexcept;

    [[nodiscard]] proto::BlockSlotMask moving_(infra::OptRef<cores::Core> core) const noexcept;
    void settle_stage_mount_(infra::OptRef<cores::Core> core, const MountCtx& mx) noexcept;

    [[nodiscard]] cores::MountState present_mount_(
        infra::OptRef<cores::Core> core,
        const MountCtx& mx
    ) noexcept;

    [[nodiscard]] cores::MountState disc_backend_ready_(
        infra::OptRef<cores::Core> core,
        proto::SlotIndex disc,
        const MountCtx& mx
    ) noexcept;

    void after_mount_answer_(infra::OptRef<cores::Core> core, const MountCtx& mx) noexcept;

    [[nodiscard]] infra::OptRef<svc::IStorageBackend> save_backend_(proto::SlotIndex si) noexcept;
    void bind_window_slots_(infra::OptRef<cores::Core> core) noexcept;

    void rest_servant_(proto::SlotIndex si, infra::OptRef<cores::Core> core) noexcept;

    void empty_servant_(proto::SlotIndex si, infra::OptRef<cores::Core> core) noexcept;

    [[nodiscard]] infra::OptRef<svc::IStorageBackend> servant_of_(
        infra::OptRef<cores::Core> core,
        proto::SlotIndex slot
    ) noexcept;

    const os::IClock& clock_;

    ICheatApply& cheats_;
    const infra::ErrorSite advise_site_;
    LogLane::Producer log_lane_;
    infra::OptRef<const svc::Vfs> vfs_;
    svc::IStorageLifecycle& storage_life_;
    svc::IStorageBackend& disc_backend_;
    svc::SaveSlotBackends& save_backends_;
    svc::disc::PrefetchParkAsker& prefetch_;
    MountStatusCell& mount_status_cell_;
    SaveExtentCell& save_extent_cell_;

    OwedMount owed_mount_;
    std::array<OwedSaveBind, SaveImageSource::kSlots + 1> owed_save_;
    OwedSaveLoad owed_load_;

    std::unique_ptr<SaveImageSource> save_src_;

    proto::link::BlockSlots slots_;
    [[no_unique_address]] proto::link::DiscAnnounce announce_{};

    static_assert(
        sizeof(proto::link::BlockSlots) < 4096 + proto::kBlockStagingBytes,
        "slots_ is an inline member of a T-RT type: its table must stay small; "
        "only the design's kBlockStagingBytes blank page may ride above 4 KiB"
    );

    proto::BlockSlotMask channel_slots_{};

    proto::BlockSlotMask channel_borrows_{};

    proto::BlockSlotMask resident_{};
    infra::Tally told_open_failures_{};
    Tally tally_{};
    svc::Generation save_bracket_gen_{};
};

static_assert(LinkOpMountSink<SlotBindings>);

}
