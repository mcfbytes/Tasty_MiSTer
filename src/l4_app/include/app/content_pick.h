// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/act_keys.h"
#include "app/addon_send.h"
#include "app/boot_restore.h"
#include "app/companion_walk.h"
#include "app/content_owed.h"
#include "app/content_request.h"
#include "app/core_loading.h"
#include "app/core_notice.h"
#include "app/core_scope.h"
#include "app/event.h"
#include "app/file_tx_level.h"
#include "app/file_tx_pieces.h"
#include "app/input/held_keys_cell.h"
#include "app/interned_file.h"
#include "app/link_tx_channel.h"
#include "app/ocram_lane_writer.h"
#include "app/load_key.h"
#include "app/load_ladder.h"
#include "app/load_walk.h"
#include "app/load_window.h"
#include "app/load_window_map.h"
#include "app/owner_tally.h"
#include "app/path_text.h"
#include "app/picked_load.h"
#include "app/load_belt.h"
#include "app/stream_io.h"
#include "app/types.h"
#include "app/ui_request.h"
#include "app/window_tally.h"
#include "cores/core_window_decl.h"
#include "cores/file_slot.h"
#include "cores/load_plan.h"
#include "cores/loader.h"
#include "cores/loader_context.h"
#include "cores/loader_memo.h"
#include "cores/tas/ram_image_recipe.h"
#include "cores/registry.h"
#include "hal/fpga_aperture.h"
#include "infra/error.h"
#include "infra/fixed_str.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"
#include "infra/prelude.h"
#include "infra/message_sum.h"
#include "infra/seat.h"
#include "infra/seat_owner_main.h"
#include "proto/conf_str.h"
#include "proto/link_op.h"
#include "proto/status_cell.h"
#include "proto/types.h"
#include "svc/file.h"

namespace mister::svc {
class Vfs;
struct DirEntry;
}

namespace mister::cores {
struct TransferRow;
}

namespace mister::app {

class MountQueue;
class NegotiatedCore;
class OwnerLadder;

class ContentPick {
    TASTY_SEAT_RESIDENT(Main);

public:
    static constexpr proto::FileSize kDerivedWholeMax{16u * 1024u * 1024u};

    struct ContentWatch {
        proto::ActKey act{};
        std::unique_ptr<svc::IFile> file{};
        std::uint64_t total = 0;
        svc::Crc32 crc{};
        proto::WideIoIndex wire_index{};
        PathText path{};
        proto::FileOffset from{};
        ContentEdge edge = ContentEdge::Content;
        bool cut_on_hold = false;
    };

    struct Out {
        std::optional<Errc> refuse{};
        bool busy = false;
        std::optional<PickedLoad> run{};
        BeltOrders orders{};
    };

    struct After {
        BeltOrders orders{};
        std::optional<PathText> companion{};
        proto::WideIoIndex slot{};
    };

    struct Armed {
        bool taken = false;
        BeltOrders orders{};
        bool busy = false;
    };

    class Host {
    public:
        [[nodiscard]] virtual bool arm_open_save(
            const ContentRequest& cr,
            UiRequest::SaveChoice choice,
            CorrelationTag tag
        ) = 0;

        virtual void refuse_busy(UiRequest::Kind asked, CorrelationTag tag) noexcept = 0;

    protected:
        Host() = default;
        Host(const Host&) = default;
        Host& operator=(const Host&) = default;
        virtual ~Host() = default;
    };

    struct Tally {
        infra::Tally long_wait_resumes{};
        infra::Tally long_wait_refusals{};
        infra::Tally long_wait_drops{};
    };

    struct Wiring {
        LinkTxChannel<SeatTag::Main>& inbox;
        const FileTxLevelCell& ftx_level_cell;
        EventQueue<SeatTag::Main>& events;
        const svc::Vfs& vfs;
        ILoadWindowMap<seat_owner::Main>& window_map;
        const NegotiatedCore& negotiated;
        const MountQueue& mounts;
        const OwnerLadder& ladder;
        const LoadBelt& belt;
        OwnerTally& owner_tally;
        ActKeys& act_keys;
        const proto::StatusCell& status_cell;
        hal::FpgaAperture aperture;
        WindowTally& windows;
        CoreNoticeCell& notices;

        infra::OptRef<const OcramLaneWriter> lane{};

        infra::OptRef<const input::HeldKeysCell> held_keys{};
    };

    explicit ContentPick(const Wiring& w) noexcept;

    ContentPick(const ContentPick&) = delete;
    ContentPick& operator=(const ContentPick&) = delete;

    template <class R>
    [[nodiscard]] Out load_file(
        UiRequest::Kind asked,
        const R& req,
        CorrelationTag tag,
        BootRestore restore,
        const cores::tas::RamImageRecipe& ram_image,
        CoreLoading::Phase loading
    );

    [[nodiscard]] After run_attached_load(
        const PickedLoad& load,
        CoreLoading::Phase loading,
        Host& host
    );

    [[nodiscard]] After order_row_content(
        const ContentRequest& cr,
        bool opensave,
        UiRequest::SaveChoice choice,
        CorrelationTag tag,
        CoreLoading::Phase loading,
        Host& host
    );

    [[nodiscard]] After launch_content(const ContentRequest& cr, CoreLoading::Phase loading);
    [[nodiscard]] After perform_content(const ContentRequest& req, CoreLoading::Phase loading);

    [[nodiscard]] Armed arm_loader(
        const ContentRequest& req,
        std::string_view save = {},
        proto::FileSize save_bytes = {}
    );

    [[nodiscard]] cores::LoaderContext loader_context_();

    struct Derived {
        std::unique_ptr<svc::IFile> file;
        std::optional<svc::Crc32> key{};
    };

    [[nodiscard]] Ex<Derived> derive_(
        const ContentRequest& req,
        std::unique_ptr<svc::IFile> raw,
        proto::FileSize size
    );

    [[nodiscard]] bool order_empty_bracket_(const ContentRequest& req, std::string_view path);

    [[nodiscard]] std::optional<ContentRequest> content_for(
        const proto::ConfStrFileRow& row,
        std::string_view path
    ) const;

    [[nodiscard]] static std::optional<PathText> bare_zip_member(
        std::string_view path,
        std::string_view exts,
        std::span<const svc::DirEntry> listing
    );

    [[nodiscard]] bool order_content_tx(
        proto::FileId file,
        ContentWatch watch,
        proto::LinkOp::FileTxPhase phase = proto::LinkOp::FileTxPhase::Whole
    );

    [[nodiscard]] BeltOrders step_watch();

    void forget_watch() noexcept;

    void watch_last_piece(FileTxPieces& pieces);
    [[nodiscard]] bool watch_answered() const noexcept;

    void drop_watch() noexcept {
        TASTY_SEAT_BODY(ContentPick);
        watch_.reset();
        last_served_ = false;
    }

    [[nodiscard]] bool last_served() const noexcept { return last_served_; }

    [[nodiscard]] bool content_watched() const noexcept { return watch_.has_value(); }

    [[nodiscard]] ContentOwed& content_owed() noexcept { return content_owed_; }

    [[nodiscard]] const ContentOwed& content_owed() const noexcept { return content_owed_; }

    [[nodiscard]] std::optional<PickedLoad>& picked_load() noexcept { return picked_load_; }

    [[nodiscard]] const std::optional<PickedLoad>& picked_load() const noexcept {
        return picked_load_;
    }

    [[nodiscard]] cores::LoaderMemo& loader_memo() noexcept { return loader_memo_; }

    [[nodiscard]] const cores::LoaderMemo& loader_memo() const noexcept { return loader_memo_; }

    [[nodiscard]] const Tally& tally() const noexcept { return tally_; }

    [[nodiscard]] std::unique_ptr<cores::ILoader> take_choice_refusal() noexcept {
        TASTY_SEAT_BODY(ContentPick);
        return std::exchange(choice_refusal_, nullptr);
    }

private:
    [[nodiscard]] Ex<proto::ConfStrFileRow> resolve_load_(const UiRequest::LoadFile& r) const;
    [[nodiscard]] Ex<proto::ConfStrFileRow> resolve_load_(const UiRequest::LoadFileByDigit& r);

    [[nodiscard]] BeltOrders plan_addons_(
        const proto::ConfStrFileRow& row,
        std::string_view pick,
        const PickedLoad& load,
        const cores::tas::RamImageRecipe& image
    );

    [[nodiscard]] Armed arm_walk_(const ContentRequest& req, const cores::CoreFactory& row);

    [[nodiscard]] Armed arm_swap_(
        const ContentRequest& req,
        std::unique_ptr<svc::IFile> file,
        svc::FileSize size,
        cores::SaveSwap swap
    );

    [[nodiscard]] std::optional<Armed> arm_window_row_(
        const cores::TransferRow& row,
        std::unique_ptr<svc::IFile>& file,
        std::unique_ptr<cores::ILoader>& loader,
        svc::FileSize size,
        const ContentRequest& req,
        std::string_view save,
        proto::FileSize save_bytes
    );

    [[nodiscard]] std::optional<PathText> zip_member_(
        const proto::ConfStrFileRow& row,
        std::string_view path
    ) const;

    [[nodiscard]] static bool wants_zip_member(std::string_view path, std::string_view exts);

    [[nodiscard]] bool streams_files_() const;

    [[nodiscard]] bool shift_held_() const;

    [[nodiscard]] bool no_mount_in_flight_() const noexcept;
    void publish_done_(UiRequest::Kind which, CorrelationTag tag) noexcept;

    [[nodiscard]] After fail_content_(const ContentRequest& req, Errc why) noexcept;
    [[nodiscard]] After drop_content_(const ContentRequest& req) noexcept;
    [[nodiscard]] Armed fail_arm_(const ContentRequest& req, Errc why) noexcept;
    void publish_refusal_(const ContentRequest& req, Errc why) noexcept;

    void inform_refusal_(const ContentRequest& req, cores::PlanRefusal refusal) noexcept;

    void forecast_(proto::FileSize size, CorrelationTag tag) noexcept;

    CorrelationTag forecast_tag_{};
    LinkTxChannel<SeatTag::Main>& inbox_;
    const FileTxLevelCell& ftx_level_cell_;
    EventQueue<SeatTag::Main>::Producer owner_events_;
    const svc::Vfs& vfs_;
    ILoadWindowMap<seat_owner::Main>& window_map_;
    const NegotiatedCore& negotiated_;
    const MountQueue& mounts_;
    const OwnerLadder& ladder_;
    const LoadBelt& belt_;
    OwnerTally& owner_tally_;
    ActKeys& act_keys_;
    const proto::StatusCell& status_cell_;
    const hal::FpgaAperture aperture_;
    WindowTally& windows_;
    CoreNoticeCell& notices_;
    infra::OptRef<const OcramLaneWriter> lane_{};
    infra::OptRef<const input::HeldKeysCell> held_keys_{};
    ContentOwed content_owed_{};
    std::optional<PickedLoad> picked_load_{};
    std::optional<ContentWatch> watch_{};
    bool last_served_ = false;

    cores::LoaderMemo loader_memo_{};

    std::unique_ptr<cores::ILoader> choice_refusal_{};
    Tally tally_{};
};

}
