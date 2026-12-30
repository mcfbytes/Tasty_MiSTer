// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string_view>

#include "app/addon_send.h"
#include "app/answered.h"
#include "app/belt_orders.h"
#include "app/companion_walk.h"
#include "app/file_tx_pieces.h"
#include "app/load_ladder.h"
#include "app/link_tx_channel.h"
#include "app/load_walk.h"
#include "app/manifest_ladder.h"
#include "app/owner_io.h"
#include "app/path_text.h"
#include "app/picked_load.h"
#include "app/rung.h"
#include "app/rung_host.h"
#include "app/rung_edges.h"
#include "app/rung_mask.h"
#include "app/rung_rows.h"
#include "cores/game_mark.h"
#include "cores/load_notice.h"
#include "cores/mount_status.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/prelude.h"
#include "infra/error.h"
#include "os/deadline.h"
#include "svc/types.h"

namespace mister::app {

inline constexpr RungMask kLoadBelt{
    RungSlot::Pieces,
    RungSlot::Load,
    RungSlot::Walk,
    RungSlot::Companion,
    RungSlot::Addons,
    RungSlot::AddonsAfter,
    RungSlot::SavestateHold
};
inline constexpr RungMask kContentOwing{
    RungSlot::SavestateHold,
    RungSlot::Pieces,
    RungSlot::Load,
    RungSlot::Walk,
    RungSlot::Companion
};
inline constexpr RungMask
    kWalkBlockers{RungSlot::Walk, RungSlot::Pieces, RungSlot::Load, RungSlot::Addons};
inline constexpr RungMask
    kWatchCutters{RungSlot::Pieces, RungSlot::Load, RungSlot::Walk, RungSlot::Companion};
inline constexpr RungMask kLoaderBusy{RungSlot::Load, RungSlot::Walk, RungSlot::Pieces};

inline constexpr RungMask kPieceRun{RungSlot::Pieces};

inline constexpr RungMask kSourced{
    RungSlot::Addons,
    RungSlot::AddonsAfter,
    RungSlot::SavestateHold,
    RungSlot::Pieces,
    RungSlot::Load,
    RungSlot::Manifest,
    RungSlot::Walk,
    RungSlot::Companion
};

constexpr bool sourced(RungMask m) noexcept {
    return m.is_subset(kSourced);
}

static_assert(
    sourced(kLoadBelt)
    && sourced(kContentOwing)
    && sourced(kWalkBlockers)
    && sourced(kWatchCutters)
    && sourced(kLoaderBusy)
    && sourced(kPieceRun)
);

class LoadBelt {
    TASTY_SEAT_RESIDENT(Main);

public:
    enum class Wait : std::uint8_t { None, Later, Now };

    struct SaveStateHold {
        PickedLoad load{};
        proto::ActKey gen{};
        os::Deadline due = os::Deadline::immediate();
    };

    struct PiecesGate {
        proto::ActKey key{};
        os::Deadline due = os::Deadline::immediate();
    };

    static constexpr std::chrono::seconds kServantSettleBound{5};

    struct Landed {
        PathText path{};
        svc::Crc32 key{};
        cores::GameMark mark{};
    };

    struct Closed {
        enum class Edge : std::uint8_t {
            None,
            ContentLoaded,
            ContentFailed,
            RestEnded,
            AddonsClosed,
            PiecesSent,
            ManifestFailed,
            ManifestDone
        };
        Edge edge = Edge::None;
        Errc why = Errc::io;
        std::optional<FileTxPieces> run{};
        std::optional<Landed> landed{};
    };

    explicit LoadBelt(const RungEdges& edges) noexcept : edges_(edges) {}

    LoadBelt(const LoadBelt&) = delete;
    LoadBelt& operator=(const LoadBelt&) = delete;

    [[nodiscard]] bool offer(BeltOrders&& orders, OwnerIo& io);
    void offer(ManifestLadder&& m);
    void offer(CompanionWalk&& c);

    void offer(LoadWalk&& w, proto::ActKey gen);
    void hold(const SaveStateHold& h);

    void gate(const PiecesGate& g);

    void refuse_walk(proto::ActKey gen) noexcept;

    [[nodiscard]] Closed step_role(RungSlot slot, IRungHost& host, proto::BindGeneration conf_gen);

    void step_companion(IRungHost& host);

    [[nodiscard]] Wait role_wait(
        RungSlot slot,
        const LinkTxChannel<SeatTag::Main>& inbox
    ) const noexcept;

    [[nodiscard]] bool tell(cores::LoadNotice notice, proto::BindGeneration conf_gen) noexcept;

    [[nodiscard]] infra::OptRef<const SaveStateHold> savestate_hold() const noexcept;
    [[nodiscard]] std::optional<SaveStateHold> take_savestate_hold() noexcept;
    [[nodiscard]] infra::OptRef<const PiecesGate> pieces_gate() const noexcept;
    void open_gate() noexcept;

    [[nodiscard]] bool refuse_gated(OwnerIo& io);
    [[nodiscard]] bool addons_after_owed() const noexcept;
    void promote_addons_after() noexcept;

    [[nodiscard]] const cores::MountStatus& walk_status() const noexcept { return walk_status_; }

    [[nodiscard]] bool walk_answered() const noexcept { return walk_answered_.has_value(); }

    [[nodiscard]] std::optional<Answered<cores::MountStatus>> take_walk_answer() noexcept;

    void cancel(OwnerIo& io) noexcept;
    void drop_manifest() noexcept;
    void drop_companion() noexcept;

    [[nodiscard]] RungMask live() const noexcept;

    [[nodiscard]] bool any_live(RungMask m) const noexcept { return live().any(m); }

    [[nodiscard]] bool empty() const noexcept { return live().is_empty(); }

    [[nodiscard]] const std::optional<LoadWalk>& walk() const noexcept { return walk_; }

    [[nodiscard]] const std::optional<CompanionWalk>& companion_walk() const noexcept {
        return companion_walk_;
    }

    [[nodiscard]] const std::optional<ManifestLadder>& manifest() const noexcept {
        return manifest_;
    }

private:
    template <class Self>
    [[nodiscard]] static auto rung_in_(Self& self, RungSlot slot) noexcept;
    [[nodiscard]] infra::OptRef<Rung> rung_(RungSlot slot) noexcept;
    [[nodiscard]] infra::OptRef<const Rung> rung_(RungSlot slot) const noexcept;

    [[nodiscard]] Closed settle_(
        RungSlot slot,
        Rung::Pass pass,
        OwnerIo& io,
        proto::BindGeneration conf_gen
    );
    [[nodiscard]] Closed close_addons_(Rung::Pass pass, OwnerIo& io);
    [[nodiscard]] Closed close_pieces_(Rung::Pass pass, OwnerIo& io);
    [[nodiscard]] Closed close_load_(Rung::Pass pass, OwnerIo& io, proto::BindGeneration conf_gen);
    [[nodiscard]] Closed close_manifest_(
        Rung::Pass pass,
        OwnerIo& io,
        proto::BindGeneration conf_gen
    );
    [[nodiscard]] Closed close_walk_(Rung::Pass pass, OwnerIo& io, proto::BindGeneration conf_gen);

    const RungEdges edges_;
    std::optional<AddonSend> addons_{};
    std::optional<AddonSend> addons_after_{};
    std::optional<SaveStateHold> ss_hold_{};
    std::optional<FileTxPieces> pieces_{};
    std::optional<PiecesGate> gate_{};
    std::optional<LoadLadder> load_{};
    std::optional<ManifestLadder> manifest_{};
    std::optional<LoadWalk> walk_{};
    std::optional<CompanionWalk> companion_walk_{};
    proto::ActKey walk_gen_{};
    cores::MountStatus walk_status_{};
    std::optional<Answered<cores::MountStatus>> walk_answered_{};
};

}
