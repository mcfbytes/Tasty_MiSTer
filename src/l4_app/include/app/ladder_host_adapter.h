// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "app/file_tx_level.h"
#include "app/game_id.h"
#include "app/input/held_keys_cell.h"
#include "app/ini_parse.h"
#include "app/link_tx_channel.h"
#include "app/lw_stage_endpoint.h"
#include "app/mount_status_cell.h"
#include "app/load_window_map.h"
#include "app/ocram_lane_writer.h"
#include "app/rung_host.h"
#include "app/option_cell.h"
#include "app/config_value_cell.h"
#include "app/owner_io.h"
#include "app/path_text.h"
#include "app/save_extent_cell.h"
#include "app/save_load_cell.h"
#include "app/save_state_attach.h"
#include "app/save_state_facts.h"
#include "app/share_grant.h"
#include "app/window_stall.h"
#include "cores/ladder_host.h"
#include "cores/mount_status.h"
#include "cores/progress.h"
#include "hal/fpga_aperture.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/park_wake.h"
#include "os/clock.h"
#include "proto/status_cell.h"
#include "svc/disc/disc_geometry.h"
#include "svc/disc/disc_read_service.h"
#include "svc/nic_control.h"
#include "svc/nic_link.h"
#include "svc/save_stage_crossings.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app {

class NegotiatedCore;

class LadderHostAdapter final : public IRungHost {
    TASTY_SEAT_RESIDENT(Main);

public:
    struct WalkAsk {
        proto::IoIndex slot{};
        PathText path{};
        proto::ActKey gen{};
    };

    struct Kept {

        std::optional<ShareGrant::Open> share{};
        bool open_live = false;

        proto::ActKey framed{};
        proto::ActKey ended{};

        proto::FileSize window_total{};
        proto::FileSize window_sent{};
        cores::Progress bar{};
        bool bar_shown = false;
        WindowStall stall{};

        [[nodiscard]] bool payload_stalled() const noexcept { return stall.stalled(); }
    };

    struct BeltFacts {
        cores::MountStatus walk{};
        bool walk_barred = true;
    };

    struct Edges {
        const FileTxLevelCell& ftx_level_cell;
        const proto::StatusCell& status_cell;
        const MountStatusCell& mount_status_cell;
        const SaveExtentCell& save_extent_cell;
        const SaveLoadCell& save_load_cell;
        const OptionCell& option_cell;
        infra::OptRef<SaveStateAttach::AskInbox> save_state_asks;
        infra::OptRef<const SaveStateFactsCell> save_state_facts;
        const ConfigCell& config_cell;
        GameIdCell& game_id_cell;
        const os::IClock& clock;

        infra::OptRef<const ConfigValueCell> config_value_cell{};

        infra::OptRef<const input::HeldKeysCell> held_keys{};

        infra::OptRef<svc::NicControlInbox> nic{};

        infra::OptRef<ShareGrantCell> share_grant{};
        std::optional<xthread::WakeRef<SeatTag::Io>> io_wake{};
        infra::OptRef<const svc::Vfs> vfs{};
        hal::FpgaAperture aperture{};

        infra::OptRef<const ILoadWindowMap<seat_owner::Main>> windows{};

        infra::OptRef<const svc::SaveStageCell> save_stages{};

        infra::OptRef<const svc::disc::DiscReadService::GeomCell> disc_geometry{};
    };

    struct Lent {
        OwnerIo& io;
        const NegotiatedCore& negotiated;
        Kept& kept;

        infra::OptRef<LwStageEndpoint> stage{};
    };

    LadderHostAdapter(const Edges& edges, const Lent& lent, const BeltFacts& belt) noexcept
        : edges_(edges),
          lent_(lent),
          belt_(belt) {}

    LadderHostAdapter(const Edges& edges, const Lent& lent) noexcept
        : LadderHostAdapter(edges, lent, BeltFacts{}) {}

    LadderHostAdapter(const Edges&&, const Lent&, const BeltFacts&) = delete;
    LadderHostAdapter(const Edges&&, const Lent&) = delete;
    LadderHostAdapter(const LadderHostAdapter&) = delete;
    LadderHostAdapter& operator=(const LadderHostAdapter&) = delete;

    [[nodiscard]] std::optional<WalkAsk> take_walk() noexcept {
        TASTY_SEAT_BODY(LadderHostAdapter);
        return std::exchange(walk_, std::nullopt);
    }

    [[nodiscard]] bool order(const proto::LinkOp& op) override;
    using cores::ILadderHost::order;
    [[nodiscard]] Ex<proto::FileId> intern_bytes(
        std::span<const std::uint8_t> bytes,
        std::string_view ext,
        hal::FabricAddr load_addr
    ) override;
    [[nodiscard]] Ex<proto::FileId> intern_path(
        std::string_view path,
        proto::FileSize size
    ) override;
    [[nodiscard]] Ex<proto::FileId> intern_piece(
        std::span<const std::uint8_t> bytes,
        std::string_view ext,
        proto::FileSize whole,
        proto::FileOffset at
    ) override;
    [[nodiscard]] cores::FileTxAnswer payload_answer(proto::ActKey16 act) override;
    [[nodiscard]] bool order_load_facts(std::span<const std::uint8_t> facts) override;
    [[nodiscard]] std::size_t link_in_flight() const noexcept override;
    [[nodiscard]] hal::Width link_width() const noexcept override;
    [[nodiscard]] proto::ActKey next_act() noexcept override;
    [[nodiscard]] cores::MountStatus mount_status() override;
    [[nodiscard]] bool order_walk(
        proto::IoIndex slot,
        std::string_view path,
        proto::ActKey gen
    ) override;
    [[nodiscard]] cores::MountStatus walk_status() override;
    [[nodiscard]] bool order_savestates(std::string_view image, proto::ActKey gen) override;
    [[nodiscard]] proto::ActKey savestates_answered() override;
    [[nodiscard]] cores::SaveExtent save_extent() override;
    [[nodiscard]] cores::SaveLoad save_load() override;
    [[nodiscard]] bool saves_quiet(std::chrono::milliseconds window) override;
    [[nodiscard]] bool images_quiet(std::chrono::milliseconds window) override;
    [[nodiscard]] std::optional<svc::disc::DiscGeometry> disc_geometry() override;
    [[nodiscard]] proto::StatusWord status_word() override;
    [[nodiscard]] std::optional<proto::FieldValue> option_choice(cores::OptionTag tag) override;
    [[nodiscard]] bool option_greyed(cores::OptionTag tag) override;
    [[nodiscard]] std::span<const std::byte> config_value(std::span<std::byte> dst) override;
    [[nodiscard]] bool boot_screen() override;
    [[nodiscard]] bool key_held(svc::EvdevCode code) override;

    [[nodiscard]] bool start_nic(svc::NicLink link) override;

    [[nodiscard]] bool relink_nic(svc::NicLink link);

    void game_identified(std::string_view image, const svc::disc::DiscIdText& serial) override;

    void reset_share() override;

    void close_share() noexcept;
    [[nodiscard]] bool fill_window(
        const hal::FabricRegion& row,
        std::span<const cores::WindowPiece> pieces
    ) override;

    [[nodiscard]] bool off_link() const noexcept override;
    [[nodiscard]] Ex<proto::FileSize> send_off_link(const OffLinkSend& send) override;
    [[nodiscard]] bool end_off_link() override;

    void drop_window() noexcept;

    [[nodiscard]] OwnerIo& io() noexcept override;

    [[nodiscard]] cores::IStagedCopy* stager() noexcept override;

private:
    void publish_closed_() noexcept;

    const Edges& edges_;
    const Lent lent_;
    const BeltFacts belt_;
    std::optional<WalkAsk> walk_{};
    void progress_(bool edge) noexcept;

    void await_lane_(OcramLaneWriter::Wait on, proto::ActKey window) noexcept;

    void close_bar_() noexcept;
};

}
