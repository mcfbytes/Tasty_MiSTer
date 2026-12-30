// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>
#include <string_view>

#include "app/content_request.h"
#include "app/load_window_map.h"
#include "app/mirror_fill.h"
#include "app/mount_ask.h"
#include "app/path_text.h"
#include "app/save_ref.h"
#include "app/slot_holding.h"
#include "app/slot_occupancy.h"
#include "app/start_chain.h"
#include "app/types.h"
#include "app/ui_request.h"
#include "cores/ladder_host.h"
#include "cores/registry.h"
#include "cores/staging_core.h"
#include "infra/error.h"
#include "infra/fixed_str.h"
#include "infra/indexed_array.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "os/deadline.h"
#include "proto/link_op.h"
#include "svc/card_writer.h"
#include "svc/mount_refusal.h"

namespace mister::svc {
class Vfs;
}

namespace mister::cores {
struct LoaderMemo;
}

namespace mister::app {

class MachineServant;
class NegotiatedCore;
class OwnerLadder;
class IRungHost;
class SlotShelf;
struct OwnerIo;

class MountQueue {
    TASTY_SEAT_RESIDENT(Main);

public:
    struct Lends {
        IRungHost& acts;
        SlotShelf& slots;
        MachineServant& machine;
        OwnerLadder& ladder;
        cores::LoaderMemo& memo;
        const NegotiatedCore& core;

        bool content_tx_live = false;
    };

    struct LoadDue {
        ContentRequest load{};
        std::optional<SaveRef> save{};
    };

    enum class RememberedFiles : std::uint8_t { AsStock, Ignore };

    struct Tally {

        infra::Tally mounts_armed{};
        infra::Tally mounts_held{};
        infra::Tally mounts_refused{};

        infra::Tally remembered_mounts_armed{};
        infra::Tally remembered_mounts_skipped{};

        infra::Tally boot_images_armed{};
        infra::Tally boot_images_skipped{};
        infra::Tally save_mounts_done{};

        infra::Tally mirror_fills{};
        infra::Tally mirror_fills_refused{};
        infra::Tally mirror_fills_skipped{};
        infra::Tally mirrors_lost{};

        infra::Tally changes_over_writes{};

        infra::Tally caps_unread{};
    };

    struct Wiring {
        const svc::Vfs& vfs;
        const svc::MountRefusalCell& refusals;
        const os::IClock& clock;
        const ILoadWindowMap<seat_owner::Main>& window_map;
        hal::FpgaAperture aperture;
    };

    explicit MountQueue(const Wiring& w) noexcept;

    MountQueue(const MountQueue&) = delete;
    MountQueue& operator=(const MountQueue&) = delete;

    void on_mount_image(const Lends& to, const MountAsk& ask);

    void arm_mount(const Lends& to, const MountAsk& ask);

    void arm_next_mount(const Lends& to);

    void after_content_tx(const Lends& to);

    [[nodiscard]] bool read_remembered_mounts(RememberedFiles files, const NegotiatedCore& core);
    void queue_boot_images(const StartChain& chain);

    [[nodiscard]] std::optional<LoadDue> step_save_mount(const Lends& to);

    void load_gone(const Lends& to, bool save_opened);

    void arm_load_save(const MountAsk& ask, const ContentRequest& load);

    void drop() noexcept;

    [[nodiscard]] std::optional<SlotHolding> ladder_ended() noexcept;

    [[nodiscard]] bool save_mount_live() const noexcept { return save_mount_.has_value(); }

    [[nodiscard]] bool mirror_filling() const noexcept {
        return save_mount_ && save_mount_->fill && save_mount_->step == SaveMount::Step::Mirror;
    }

    [[nodiscard]] bool save_holds_load() const noexcept {
        return save_mount_ && save_mount_->then_load;
    }

    [[nodiscard]] bool mount_held() const noexcept { return held_mount_.has_value(); }

    [[nodiscard]] bool idle(const OwnerLadder& ladder) const noexcept {
        return !mount_busy_(ladder) && !held_mount_.has_value() && !start_mounts_live_();
    }

    [[nodiscard]] std::string_view mounted_path(proto::SlotIndex slot) const noexcept {
        const auto held = mounted_.find(slot);
        return held ? held->path.view() : std::string_view{};
    }

    [[nodiscard]] bool announced(proto::SlotIndex slot) const noexcept {
        return announced_.contains(slot);
    }

    [[nodiscard]] std::size_t start_mounts_owed() const noexcept { return start_mounts_.size(); }

    [[nodiscard]] const Tally& tally() const noexcept { return tally_; }

private:
    friend struct MountQueueTestAccess;
    struct SaveMount;

    static constexpr std::chrono::nanoseconds kSaveMountBound = cores::kDiscMountBoundNs;

    static constexpr std::chrono::milliseconds kDriveHold{700};

    static constexpr std::chrono::milliseconds kDriveRest{1500};

    void arm_ladder_(const Lends& to, const MountAsk& ask, const cores::CoreFactory& row);
    void arm_plain_mount_(const Lends& to, const MountAsk& ask);

    void arm_servant_mount_(const Lends& to, const MountAsk& ask);
    void arm_start_mount_(const Lends& to, const MountAsk& ask);

    [[nodiscard]] static std::optional<proto::FioIndexByte> pick_index_word_(
        const NegotiatedCore& core,
        proto::IoIndex index,
        std::string_view path
    );
    void arm_boot_image_(const NegotiatedCore& core, const MountAsk& ask);

    [[nodiscard]] std::string default_image_(const NegotiatedCore& core, std::string_view exts);
    [[nodiscard]] bool start_mounts_live_() const noexcept;
    void finish_save_mount_(const Lends& to, bool ok, bool quiet = false);

    [[nodiscard]] std::optional<svc::MountRefusal> refusal_at_(proto::SlotIndex slot) noexcept;

    enum class Known : std::uint8_t { Waits, Finished, LoadDue };

    [[nodiscard]] Known on_known_(const Lends& to, proto::SlotIndex slot);

    [[nodiscard]] std::optional<LoadDue> on_timeout_(const Lends& to, proto::SlotIndex slot);

    [[nodiscard]] bool rested_(cores::ILadderHost& acts);

    [[nodiscard]] bool order_unmount_(
        cores::ILadderHost& acts,
        const SaveMount& m,
        proto::SlotIndex slot
    );
    void advance_unmount_(cores::ILadderHost& acts, proto::SlotIndex slot);
    void advance_detach_(cores::ILadderHost& acts, proto::SlotIndex slot);
    void advance_attach_(cores::ILadderHost& acts, proto::SlotIndex slot);

    [[nodiscard]] std::optional<proto::WideIoIndex> caps_word_(
        const NegotiatedCore& core,
        const SaveMount& m
    );

    [[nodiscard]] bool order_savestates_(const Lends& to, SaveMount& m);
    [[nodiscard]] std::string_view savestate_name_(
        const NegotiatedCore& core,
        const SaveMount& m
    ) const;

    [[nodiscard]] bool savestates_home_(const Lends& to, const SaveMount& m);

    [[nodiscard]] bool begin_mirror_(const NegotiatedCore& core, SaveMount& m);

    void advance_mirror_();

    [[nodiscard]] bool announce_(cores::ILadderHost& acts, proto::SlotIndex slot);

    [[nodiscard]] bool order_class_mount_(
        cores::ILadderHost& acts,
        const MountAsk& ask,
        proto::FileSize bytes
    );

    [[nodiscard]] bool order_class_eject_(cores::ILadderHost& acts, proto::IoIndex index);

    [[nodiscard]] bool mount_busy_(const OwnerLadder& ladder) const noexcept;
    static void publish_refusal_(
        OwnerIo& io,
        UiRequest::Kind which,
        Errc code,
        CorrelationTag tag
    ) noexcept;
    static void publish_done_(OwnerIo& io, UiRequest::Kind which, CorrelationTag tag) noexcept;

    const svc::Vfs& vfs_;
    svc::CardWriter card_;
    const svc::MountRefusalCell& refusals_;
    svc::MountRefusalCell::Reader refusal_reader_{};
    const os::IClock& clock_;
    const ILoadWindowMap<seat_owner::Main>& window_map_;
    hal::FpgaAperture aperture_{};
    Tally tally_{};

    bool start_pick_ladder_ = false;

    std::optional<SlotHolding> before_ladder_{};

    bool tx_deferred_ = false;

    std::optional<MountAsk> held_mount_;

    struct SaveMount {

        enum class Step : std::uint8_t {
            Unmount,
            Mirror,
            Act,
            SaveStates,
            Announce,
            ClassHalf,
        };

        [[nodiscard]] static Step first_step(const MountAsk& ask) noexcept {
            return ask.path.view().empty() ? Step::Unmount : Step::Mirror;
        }

        MountAsk ask{};
        Step step = first_step(ask);
        proto::ActKey gen{};
        proto::ActKey savestate_gen{};
        proto::FileSize bytes{};
        os::Deadline due{os::Deadline::immediate()};

        bool bracketed = false;

        std::optional<ContentRequest> then_load{};
        bool start = false;

        bool class_follows = false;

        std::optional<MirrorFill> fill{};

        bool old_gone = false;

        std::chrono::milliseconds quiet{};
        os::Deadline quiet_from{os::Deadline::immediate()};

        bool drive_rests = false;
        os::Deadline drive_from{os::Deadline::immediate()};

        std::optional<proto::WideIoIndex> caps_word{};

        [[nodiscard]] std::optional<proto::WideIoIndex> index_word() const noexcept {
            if (caps_word || !ask.index_word)
                return caps_word;
            return proto::WideIoIndex::of(*ask.index_word);
        }
    };

    std::optional<SaveMount> save_mount_;

    struct SlotImage {
        PathText path{};
        bool opened = false;
    };

    infra::IndexedArray<SlotImage, proto::kBlockSlots, proto::SlotIndex> mounted_{};

    proto::BlockSlotMask announced_{};

    std::deque<MountAsk> start_mounts_{};

    std::deque<MountAsk> boot_images_{};
};

}
