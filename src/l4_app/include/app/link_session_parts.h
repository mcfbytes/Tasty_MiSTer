// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <span>

#include "app/bay_releases.h"
#include "app/board_ops.h"
#include "app/fabric_state.h"
#include "app/built_core.h"
#include "app/autosave_cells.h"
#include "app/config_value_cell.h"
#include "app/diag_counters.h"
#include "app/file_tx_level.h"
#include "app/identity_record.h"
#include "app/link_session_cells.h"
#include "app/mount_status_cell.h"
#include "app/option_cell.h"
#include "app/save_extent_cell.h"
#include "app/save_load_cell.h"
#include "app/session_level.h"
#include "app/ini_parse.h"
#include "app/input/rumble_players_cell.h"
#include "app/input/wheel_players_cell.h"
#include "app/uart_mode.h"
#include "cores/mount_reads.h"
#include "cores/remount_asked.h"
#include "cores/save_copy_level.h"
#include "app/log_lane.h"
#include "infra/opt_ref.h"
#include "infra/xthread/telemetry.h"
#include "infra/xthread/park_wake.h"
#include "infra/xthread/wake_flag.h"
#include "hal/doorbell_policy.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "hal/aperture_node_decl.h"
#include "hal/board_link.h"
#include "hal/fpga_aperture.h"
#include "hal/pin_levels.h"
#include "hal/reg_port.h"
#include "hal/sys_directory.h"
#include "os/types.h"
#include "os/uio_line_space.h"
#include "proto/link/status_snapshot.h"
#include "proto/status_cell.h"
#include "svc/file_slot_backend.h"
#include "svc/mount_refusal.h"

namespace mister::infra::xthread {
struct RtStats;
}

namespace mister::reactor {
class Executive;
struct CoreState;
}

namespace mister::os {
class IClock;
}

namespace mister::proto {
class IStorageChannel;
class SlotDesk;
}

namespace mister::svc {
class SaveStageKeeper;
class Vfs;
class IStorageLifecycle;
class IStorageBackend;
}

namespace mister::svc::disc {
class DiscReadService;
class PrefetchParkAsker;
}

namespace mister::svc::input {
class InputEmitter;
}

namespace mister::app {

class VideoWire;
class OsdWire;
template <SeatTag Producer>
class LinkTxChannel;
template <SeatTag Consumer>
class LinkRxChannel;
class LinkRouter;
class ICheatApply;

namespace pcm {
class PcmRingFeeder;
class MailboxRelay;
}
class DiskRelays;
class SaveUploadRelay;
class WindowJobService;
class SwitchPark;

struct LinkSessionParts {

    struct Services {
        pcm::PcmRingFeeder& feeder;
        svc::disc::PrefetchParkAsker& prefetch;
        pcm::MailboxRelay& mailbox;
        DiskRelays& disks;
        SaveUploadRelay& saves;
        svc::disc::DiscReadService& discs;
        WindowJobService& window_jobs;
        svc::SaveSlotBackends& save_backends;
        svc::IStorageLifecycle& storage_life;
        svc::IStorageBackend& disc_backend;
    };

    VideoWire& video;
    const input::RumblePlayersCell& rumble_players;
    OsdWire& osd;

    LinkTxChannel<SeatTag::Main>& link_inbox;
    LinkRxChannel<SeatTag::Main>& link_rx;

    FabricCell& fabric_cell;
    SwitchPark& switch_park;
    const ConfigCell& config_cell;

    IdentityRecordCell& identity_record_cell;

    DiagCountersCell& diag_cell;
    proto::StatusCell& status_cell;
    OptionCell& option_cell;
    ConfigValueCell& config_value_cell;
    MountStatusCell& mount_status_cell;
    SaveExtentCell& save_extent_cell;
    SaveLoadCell& save_load_cell;
    FileTxLevelCell& file_tx_level_cell;
    SessionLevelCell& session_level_cell;
    LinkSessionCells& cells;
    LinkTxChannel<SeatTag::Ui>& ui_inbox;

    LinkTxChannel<SeatTag::Input>& input_inbox;
    LinkRouter& router;

    infra::OptRef<const xthread::Telemetry<std::uint32_t, SeatTag::Diag>> diag_ask{};

    hal::PinLevelCell& pin_levels;
    xthread::WakeRef<SeatTag::Main> main_wake;
    reactor::Executive& exec;
    reactor::CoreState& core_state;
    const os::IClock& clock;

    svc::input::InputEmitter& input_emitter;
    LogLane& log_lane;

    ICheatApply& cheats;

    CoreBay& bay;
    BayReleasesCell& bay_releases;

    infra::OptRef<const svc::Vfs> vfs{};

    infra::OptRef<UartModeController::Handoffs> uart_handoffs{};

    hal::DoorbellPolicy doorbells{};

    infra::OptRef<hal::IBoardLink> board_link{};
    hal::FpgaAperture fpga_mem{};
    hal::ApertureNodeDecl aperture_node{};
    hal::PhysRegion lw_window{};
    std::span<std::uint32_t> lw_image{};

    infra::OptRef<hal::IRegPort<hal::SysDirectory>> lw_header{};
    os::UioLineSpace doorbell_nodes{};
    os::CpuMask doorbell_cpus{};

    infra::OptRef<const proto::link::StatusSnapshotCell> status_snapshots{};

    infra::OptRef<proto::IStorageChannel> storage_channel{};

    infra::OptRef<proto::SlotDesk> slot_desk{};

    infra::OptRef<xthread::WakeFlag> disk_activity{};

    infra::OptRef<cores::RemountCell> remount{};
    infra::OptRef<cores::MountReadsCell> mount_reads{};
    infra::OptRef<svc::MountRefusalCell> mount_refusals{};

    infra::OptRef<svc::SaveStageKeeper> save_keeper{};

    BoardOps board_ops{};

    infra::OptRef<const cores::SaveCopyCell> save_copy{};
    Services services;

    infra::OptRef<OsdMaskCell> osd_mask_cell{};

    infra::OptRef<const input::WheelPlayersCell> wheel_players{};
};

struct SessionSeats {

    VideoWire& video;
    const input::RumblePlayersCell& rumble_players;
    OsdWire& osd;

    LinkTxChannel<SeatTag::Main>& link_inbox;
    LinkRxChannel<SeatTag::Main>& link_rx;
    FabricCell& fabric_cell;
    SwitchPark& switch_park;
    const ConfigCell& config_cell;
    IdentityRecordCell& identity_record_cell;

    DiagCountersCell& diag_cell;
    proto::StatusCell& status_cell;
    OptionCell& option_cell;
    ConfigValueCell& config_value_cell;
    MountStatusCell& mount_status_cell;
    SaveExtentCell& save_extent_cell;
    SaveLoadCell& save_load_cell;
    FileTxLevelCell& file_tx_level_cell;
    SessionLevelCell& session_level_cell;
    LinkSessionCells& cells;

    LinkTxChannel<SeatTag::Ui>& ui_inbox;
    LinkTxChannel<SeatTag::Input>& input_inbox;
    LinkRouter& router;

    infra::OptRef<const xthread::Telemetry<std::uint32_t, SeatTag::Diag>> diag_ask{};
    hal::PinLevelCell& pin_levels;

    xthread::WakeRef<SeatTag::Main> main_wake;
    reactor::Executive& exec;
    reactor::CoreState& core_state;
    const os::IClock& clock;

    svc::input::InputEmitter& input_emitter;
    LogLane& log_lane;
    ICheatApply& cheats;

    CoreBay& bay;
    BayReleasesCell& bay_releases;

    infra::OptRef<const svc::Vfs> vfs{};

    infra::OptRef<UartModeController::Handoffs> uart_handoffs{};

    hal::DoorbellPolicy doorbells{};
    infra::OptRef<hal::IBoardLink> board_link{};
    hal::FpgaAperture fpga_mem{};
    hal::ApertureNodeDecl aperture_node{};
    hal::PhysRegion lw_window{};
    std::span<std::uint32_t> lw_image{};
    infra::OptRef<hal::IRegPort<hal::SysDirectory>> lw_header{};
    os::UioLineSpace doorbell_nodes{};
    os::CpuMask doorbell_cpus{};
    infra::OptRef<const proto::link::StatusSnapshotCell> status_snapshots{};
    infra::OptRef<proto::IStorageChannel> storage_channel{};
    infra::OptRef<proto::SlotDesk> slot_desk{};
    infra::OptRef<xthread::WakeFlag> disk_activity{};
    infra::OptRef<cores::RemountCell> remount{};
    infra::OptRef<cores::MountReadsCell> mount_reads{};
    infra::OptRef<svc::MountRefusalCell> mount_refusals{};
    infra::OptRef<svc::SaveStageKeeper> save_keeper{};
    BoardOps board_ops{};
    infra::OptRef<const cores::SaveCopyCell> save_copy{};

    LinkSessionParts::Services services;
    infra::OptRef<OsdMaskCell> osd_mask_cell{};

    infra::OptRef<const input::WheelPlayersCell> wheel_players{};

    [[nodiscard]] LinkSessionParts parts() const noexcept {
        return LinkSessionParts{
            .video = video,
            .rumble_players = rumble_players,
            .osd = osd,
            .link_inbox = link_inbox,
            .link_rx = link_rx,
            .fabric_cell = fabric_cell,
            .switch_park = switch_park,
            .config_cell = config_cell,
            .identity_record_cell = identity_record_cell,
            .diag_cell = diag_cell,
            .status_cell = status_cell,
            .option_cell = option_cell,
            .config_value_cell = config_value_cell,
            .mount_status_cell = mount_status_cell,
            .save_extent_cell = save_extent_cell,
            .save_load_cell = save_load_cell,
            .file_tx_level_cell = file_tx_level_cell,
            .session_level_cell = session_level_cell,
            .cells = cells,
            .ui_inbox = ui_inbox,
            .input_inbox = input_inbox,
            .router = router,
            .diag_ask = diag_ask,
            .pin_levels = pin_levels,
            .main_wake = main_wake,
            .exec = exec,
            .core_state = core_state,
            .clock = clock,
            .input_emitter = input_emitter,
            .log_lane = log_lane,
            .cheats = cheats,
            .bay = bay,
            .bay_releases = bay_releases,
            .vfs = vfs,
            .uart_handoffs = uart_handoffs,
            .doorbells = doorbells,
            .board_link = board_link,
            .fpga_mem = fpga_mem,
            .aperture_node = aperture_node,
            .lw_window = lw_window,
            .lw_image = lw_image,
            .lw_header = lw_header,
            .doorbell_nodes = doorbell_nodes,
            .doorbell_cpus = doorbell_cpus,
            .status_snapshots = status_snapshots,
            .storage_channel = storage_channel,
            .slot_desk = slot_desk,
            .disk_activity = disk_activity,
            .remount = remount,
            .mount_reads = mount_reads,
            .mount_refusals = mount_refusals,
            .save_keeper = save_keeper,
            .board_ops = board_ops,
            .save_copy = save_copy,
            .services = services,
            .osd_mask_cell = osd_mask_cell,
            .wheel_players = wheel_players,
        };
    }
};

}
