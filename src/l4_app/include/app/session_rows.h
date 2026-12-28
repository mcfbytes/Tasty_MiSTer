// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "app/carrier.h"
#include "app/core_block_row.h"
#include "app/rows_ctx.h"
#include "app/input/rumble_players_cell.h"
#include "app/input/wheel_players_cell.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/xthread/rt_stats.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"
#include "proto/link/snapshot_status_source.h"
#include "proto/link/block_poll_route.h"
#include "proto/link/decoder_row.h"
#include "proto/link/spi_block_decoder.h"
#include "proto/link/spi_conf_str_decoder.h"
#include "proto/link/spi_identify_decoder.h"
#include "proto/link/spi_status_source.h"
#include "proto/status_cell.h"
#include "proto/link/status_decoder.h"
#include "proto/link/status_snapshot.h"
#include "proto/types.h"
#include "proto/user_io/poll_params.h"
#include "proto/link/poll_reader.h"
#include "reactor/link_decoder.h"

namespace mister::cores {
class Core;
}

namespace mister::hal {
class ICoreSignals;
}

namespace mister::proto {
class ILinkRouter;
class ISessionLive;
}

namespace mister::proto::link {
class BlockSlots;
class CoreSession;
}

namespace mister::app {

class LinkBinder;
class OsdWire;
class SessionBindings;

class SessionRows final : private proto::user_io::IPollParams {
    TASTY_SEAT_RESIDENT(RT);

public:
    struct Tally {

        infra::Tally census_row_drops{};
    };

    struct Wiring {
        hal::ICoreSignals& signals;
        proto::ILinkRouter& router;
        const proto::ISessionLive& live;
        proto::link::CoreSession& session;
        SessionBindings& bindings;
        LinkBinder& binder;
        proto::link::BlockSlots& slots;
        OsdWire& osd;
        const input::RumblePlayersCell& rumble_players;

        proto::StatusCell& status_cell;

        infra::OptRef<const proto::link::StatusSnapshotCell> status_snapshots{};

        infra::OptRef<const input::WheelPlayersCell> wheel_players{};
    };

    explicit SessionRows(const Wiring& w) noexcept;
    SessionRows(const SessionRows&) = delete;
    SessionRows& operator=(const SessionRows&) = delete;

    [[nodiscard]] Ex<void> rebind_census(
        std::span<const reactor::LinkDecoderDecl> rows,
        infra::OptRef<cores::Core> owner,
        const RowsCtx& cx
    );

    [[nodiscard]] Ex<void> rebind_pre_session(
        proto::BindGeneration gen,
        infra::OptRef<cores::Core> owner,
        const RowsCtx& cx
    );

    void bind_status_route(Carrier route, proto::BuildGeneration gen) noexcept;

    void bind_events_route(Carrier route) noexcept;

    [[nodiscard]] std::span<const reactor::LinkDecoderDecl> census_rows(
        std::array<reactor::LinkDecoderDecl, kMaxServices>& out,
        infra::OptRef<cores::Core> current,
        const RowsCtx& cx
    ) noexcept;

    [[nodiscard]] std::optional<bool> latch_osd_edge();

    void publish_status_word(const RowsCtx& cx) noexcept;

    void on_fabric_reprogrammed() noexcept;

    void disarm_polls(const RowsCtx& cx) noexcept;

    void arm_session_polls(
        bool front_end,
        std::span<const proto::user_io::PollShape> declared,
        const RowsCtx& cx
    ) noexcept;

    void bind_block_poll(proto::link::BlockPollRoute route) noexcept {
        block_poll_ = route;
        block_decoder_.bind_route(route);
    }

    void bind_block_drain(infra::OptRef<cores::Core> current) noexcept;

    [[nodiscard]] proto::user_io::IPollParams& poll_params() noexcept { return *this; }

    [[nodiscard]] const proto::StatusCell& status_cell() const noexcept { return status_cell_; }

    [[nodiscard]] const proto::link::StatusDecoder& status_decoder() const noexcept {
        return status_decoder_;
    }

    [[nodiscard]] const proto::link::SnapshotStatusSource& snapshot_status_source() const noexcept {
        return snapshot_status_source_;
    }

    [[nodiscard]] Carrier status_route() const noexcept { return status_route_; }

    [[nodiscard]] Carrier events_route() const noexcept { return events_route_; }

    [[nodiscard]] const proto::link::SpiConfStrDecoder& conf_str_decoder() const noexcept {
        return conf_str_decoder_;
    }

    [[nodiscard]] const proto::link::SpiBlockDecoder& block_decoder() const noexcept {
        return block_decoder_;
    }

    [[nodiscard]] const proto::link::PollReader& info_poll() const noexcept { return info_poll_; }

    [[nodiscard]] const proto::link::PollReader& rumble_poll() const noexcept {
        return rumble_poll_;
    }

    [[nodiscard]] const proto::link::PollReader& wheel_force_poll() const noexcept {
        return wheel_force_poll_;
    }

    [[nodiscard]] const Tally& tally() const noexcept { return tally_; }

private:
    [[nodiscard]] proto::ParamSet issued_params(proto::user_io::PollShape s) noexcept override;

    [[nodiscard]] std::size_t put_census_row_(
        std::span<reactor::LinkDecoderDecl> out,
        std::size_t n,
        const reactor::LinkDecoderDecl& row
    ) noexcept;

    OsdWire& osd_;
    const input::RumblePlayersCell& rumble_players_;

    proto::StatusWord status_scratch_{};
    proto::StatusCell& status_cell_;

    proto::link::SpiIdentifyDecoder identify_decoder_;
    proto::link::DecoderRow<proto::link::SpiIdentifyDecoder> identify_row_{identify_decoder_};
    proto::link::StatusDecoder status_decoder_;
    proto::link::DecoderRow<proto::link::StatusDecoder> status_row_{status_decoder_};
    proto::link::SpiStatusSource spi_status_source_;
    proto::link::SnapshotStatusSource snapshot_status_source_;
    infra::OptRef<const proto::link::StatusSnapshotCell> status_snapshots_{};
    Carrier status_route_ = Carrier::Spi;
    Carrier events_route_ = Carrier::Spi;
    proto::link::SpiConfStrDecoder conf_str_decoder_;
    proto::link::DecoderRow<proto::link::SpiConfStrDecoder> conf_str_row_{conf_str_decoder_};
    proto::link::SpiBlockDecoder block_decoder_;

    CoreBlockRow block_row_{block_decoder_};
    proto::link::PollReader info_poll_;
    proto::link::DecoderRow<proto::link::PollReader> info_row_{info_poll_};
    proto::link::PollReader rumble_poll_;

    input::RumblePlayersCell::Reader rumble_pads_reader_{};
    svc::PlayerMask rumble_pads_{};
    proto::link::DecoderRow<proto::link::PollReader> rumble_row_{rumble_poll_};
    infra::OptRef<const input::WheelPlayersCell> wheel_players_;
    proto::link::PollReader wheel_force_poll_;
    input::WheelPlayersCell::Reader wheel_players_reader_{};
    svc::PlayerMask wheels_{};
    proto::link::DecoderRow<proto::link::PollReader> wheel_force_row_{wheel_force_poll_};

    struct DeclaredPoll {
        TASTY_SEAT_RESIDENT(RT);

        DeclaredPoll(
            const Wiring& w,
            proto::user_io::IPollParams& params,
            proto::user_io::PollShape shape
        ) noexcept
            : reader(w.router, w.live, params, shape) {}

        DeclaredPoll(const DeclaredPoll&) = delete;
        DeclaredPoll& operator=(const DeclaredPoll&) = delete;
        proto::link::PollReader reader;
        proto::link::DecoderRow<proto::link::PollReader> row{reader};
    };

    static constexpr std::array kDeclarablePolls{
        proto::user_io::PollShape::KbdController,
        proto::user_io::PollShape::ChangeCounter
    };
    std::array<DeclaredPoll, kDeclarablePolls.size()> declared_polls_;
    proto::link::BlockPollRoute block_poll_ = proto::link::BlockPollRoute::Spi;

    bool osd_visible_last_ = false;
    Tally tally_{};
};

}
