// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "infra/xthread/counter.h"
#include "infra/error.h"
#include "infra/indexed_array.h"
#include "infra/xthread/loan_channel.h"
#include "infra/xthread/park_wake.h"
#include "infra/opt_ref.h"
#include "infra/xthread/polled.h"
#include "infra/xthread/pool_slot.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/block_geometry.h"
#include "proto/slot_attributes.h"
#include "proto/slot_floors.h"
#include "proto/storage_channel.h"
#include "svc/block_ctl.h"
#include "svc/io_coworker.h"
#include "svc/save_files_on_io.h"
#include "svc/slot_arena.h"
#include "svc/storage_backend.h"
#include "svc/storage_lifecycle.h"

namespace mister::svc {

class StorageService final : public proto::IStorageChannel,
                             public IStorageLifecycle,
                             public IIoCoworker,
                             public ISaveFilesOnIo {
    TASTY_SEAT_MEDIATOR(Io, RT);

public:
    static constexpr unsigned kSlots = proto::kBlockSlots;
    static constexpr std::uint32_t kArenaBytes = proto::kBlockStagingBytes;

    using Data = xthread::LoanChannel<SlotArena, kSlots, SeatTag::RT, SeatTag::Io>;
    using Ctl = xthread::LoanChannel<BlockCtl, kSlots, SeatTag::RT, SeatTag::Io>;

    StorageService() noexcept : data_(xthread::Polled{}), ctl_(xthread::Polled{}) {}

    explicit StorageService(infra::OptRef<const proto::SlotFloors> floors) noexcept
        : data_(xthread::Polled{}),
          ctl_(xthread::Polled{}),
          floors_(floors) {}

    explicit StorageService(
        xthread::WakeRef<SeatTag::Io> io_wake,
        infra::OptRef<const proto::SlotFloors> floors = {}
    ) noexcept
        : data_(io_wake),
          ctl_(io_wake),
          floors_(floors) {}

    ~StorageService() override;

    struct Work {
        infra::OptRef<SlotArena> arena{};
        proto::StorageCompletion answer{};
        SlotBindGen gen{};

        infra::OptRef<const BlockCtl> hand{};

        infra::OptRef<const BlankSaveSpec> blank{};
        bool performed = false;
    };

    struct Outcome {
        proto::StorageStatus status = proto::StorageStatus::Ok;
        Error fault{};
    };

    void on(
        const proto::StorageRequest::Fetch& a,
        const proto::StorageRequest::Head& h,
        Work& w
    ) noexcept;
    void on(
        const proto::StorageRequest::ReadAhead& a,
        const proto::StorageRequest::Head& h,
        Work& w
    ) noexcept;
    void on(
        const proto::StorageRequest::Write& a,
        const proto::StorageRequest::Head& h,
        Work& w
    ) noexcept;
    void on(
        const proto::StorageRequest::Create& a,
        const proto::StorageRequest::Head& h,
        Work& w
    ) noexcept;
    void on(
        const proto::StorageRequest::Flush& a,
        const proto::StorageRequest::Head& h,
        Work& w
    ) noexcept;
    void on(
        const proto::StorageRequest::Attach& a,
        const proto::StorageRequest::Head& h,
        Work& w
    ) noexcept;
    void on(
        const proto::StorageRequest::Detach& a,
        const proto::StorageRequest::Head& h,
        Work& w
    ) noexcept;
    void misrouted(const proto::StorageRequest& r, Work& w) noexcept;

    void serve() noexcept override;

    [[nodiscard]] bool idle() const noexcept override;

    [[nodiscard]] bool quiescent() const noexcept override;

    void on_stop() noexcept override;

    [[nodiscard]] ISaveFilesOnIo::Save save_on_io(proto::SlotIndex slot) const noexcept override;

    [[nodiscard]] std::uint32_t abandoned() const noexcept { return abandoned_.get(); }

    [[nodiscard]] Data& data_channel_for_test() noexcept { return data_; }

    [[nodiscard]] std::optional<proto::StorageSeq> submit(
        const proto::StorageRequest&
    ) noexcept override;
    [[nodiscard]] std::optional<proto::StorageCompletion> reap() noexcept override;
    [[nodiscard]] HandsOut hands_out() const noexcept override;
    [[nodiscard]] std::optional<HomeWindow> window(proto::SlotIndex) const noexcept override;
    [[nodiscard]] std::span<std::uint8_t> claim(proto::SlotIndex) noexcept override;
    void install(proto::SlotIndex, const proto::ResidentWindow&) noexcept override;

    [[nodiscard]] bool stage_backend(
        proto::SlotIndex,
        IStorageBackend&,
        std::span<const std::byte> order,
        infra::OptRef<const BlankSaveSpec> blank
    ) noexcept override;
    [[nodiscard]] bool stage_image(
        proto::SlotIndex,
        IStorageBackend&,
        std::span<const std::byte> order,
        std::span<const DiskFormatRow> formats
    ) noexcept override;
    [[nodiscard]] bool release_slot(proto::SlotIndex) noexcept override;
    [[nodiscard]] bool quiesced() const noexcept override;

private:
    friend struct StorageServiceTestAccess;

    void own_all_() noexcept;

    struct StageRiders {
        infra::OptRef<const BlankSaveSpec> blank{};
        std::span<const DiskFormatRow> formats{};
    };

    [[nodiscard]] bool stage_(
        proto::SlotIndex slot,
        IStorageBackend& backend,
        std::span<const std::byte> order,
        const StageRiders& riders
    ) noexcept;

    static void set_order_(
        BlockCtl& hand,
        std::span<const std::byte> order,
        const StageRiders& riders
    ) noexcept;

    [[nodiscard]] bool home_(proto::SlotIndex slot) const noexcept;

    [[nodiscard]] bool held_() const noexcept;

    void serve_one_() noexcept;

    void perform_(const proto::StorageRequest& ask, Work& w) noexcept;

    [[nodiscard]] infra::OptRef<IStorageBackend> live_(
        proto::SlotIndex slot,
        const Work& w
    ) const noexcept;

    [[nodiscard]] Outcome fetch_bytes_(
        const proto::StorageRequest::Fetch& a,
        const proto::StorageRequest::Head& h,
        SlotArena& arena,
        IStorageBackend& b
    ) noexcept;
    [[nodiscard]] Outcome fetch_track_(
        const proto::StorageRequest::Fetch& a,
        SlotArena& arena,
        IStorageBackend& b
    ) noexcept;

    void finish_(const Outcome& o, Work& w, const proto::StorageCompletion& c) noexcept;
    Data data_;
    Ctl ctl_;
    infra::OptRef<const proto::SlotFloors> floors_{};

    struct Rt {

        class Slot {
            TASTY_SEAT_RESIDENT(RT);

        public:
            [[nodiscard]] Data::Loan& hand() noexcept { return data_hand_; }

            [[nodiscard]] const Data::Loan& hand() const noexcept { return data_hand_; }

            [[nodiscard]] Ctl::Loan& ctl() noexcept { return ctl_hand_; }

            [[nodiscard]] const Ctl::Loan& ctl() const noexcept { return ctl_hand_; }

            [[nodiscard]] bool home() const noexcept { return data_hand_ && ctl_hand_; }

            void drop_hands() noexcept {
                data_hand_ = Data::Loan{};
                ctl_hand_ = Ctl::Loan{};
            }

            [[nodiscard]] infra::OptRef<IStorageBackend>& stage() noexcept { return stage_; }

            [[nodiscard]] SlotBindGen gen() const noexcept { return gen_; }

            void next_bind() noexcept { gen_ = gen_.next(); }

        private:
            Data::Loan data_hand_{};
            Ctl::Loan ctl_hand_{};
            infra::OptRef<IStorageBackend> stage_{};
            SlotBindGen gen_{};
        };

        infra::IndexedArray<Slot, kSlots, proto::SlotIndex> slots{};
        bool owned = false;
    };

    Rt rt_{};

    struct Io {
        class Slot {
            TASTY_SEAT_RESIDENT(Io);

        public:
            [[nodiscard]] bool serves(SlotBindGen gen) const noexcept { return gen == served_; }

            void serve(SlotBindGen gen) noexcept { served_ = gen; }

            void attached(
                infra::OptRef<IStorageBackend> file,
                std::optional<proto::FileSize> extent,
                proto::MountClass mount,
                infra::OptRef<const BlankSaveSpec> blank,
                proto::StorageSeq attach
            ) noexcept {
                save_ = ISaveFilesOnIo::Save{
                    .file = file,
                    .extent = extent,
                    .growable = mount == proto::MountClass::Save,
                    .mount = mount,
                    .gen = save_.gen.next(),
                    .attach = attach,
                    .blank = blank
                };
            }

            void detached() noexcept { save_ = ISaveFilesOnIo::Save{.gen = save_.gen.next()}; }

            [[nodiscard]] const ISaveFilesOnIo::Save& save() const noexcept { return save_; }

        private:
            SlotBindGen served_{};
            ISaveFilesOnIo::Save save_{};
        };

        infra::IndexedArray<Slot, kSlots, proto::SlotIndex> slots{};
    };

    Io io_{};

    xthread::Counter submits_, completions_, errors_, refusals_, depth_max_, request_misrouted_;
    xthread::Counter abandoned_{};
};

static_assert(sizeof(StorageService) > 256u * 1024u, "one window per slot dominates");

}
