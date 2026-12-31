// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <type_traits>

#include "app/aperture_window_map.h"
#include "app/autosave_cells.h"
#include "app/bay_releases.h"
#include "app/built_core.h"
#include "app/cheat_blob_cell.h"
#include "app/cheat_catalog_cell.h"
#include "app/cmd_fifo.h"
#include "app/conf_str_cell.h"
#include "app/config_value_cell.h"
#include "app/core_frame_record.h"
#include "app/diag_counters.h"
#include "app/disk_lane_grant.h"
#include "app/disk_lane_route.h"
#include "app/disk_relays.h"
#include "app/event.h"
#include "app/fabric_state.h"
#include "app/file_tx_level.h"
#include "app/frame_demand.h"
#include "app/identity_record.h"
#include "app/ini_cell.h"
#include "app/ini_problems.h"
#include "app/video_ini_cell.h"
#include "app/video_pump_cells.h"
#include "app/video_wire_cells.h"
#include "app/core_mode_cell.h"
#include "app/bootcore_offer.h"
#include "app/display_id.h"
#include "app/ini_parse.h"
#include "app/info_notice.h"
#include "app/input/raw_key_edge.h"
#include "app/ladder_cell.h"
#include "app/link_rx_channel.h"
#include "app/link_session_cells.h"
#include "app/link_tx_channel.h"
#include "app/log_lane.h"
#include "app/mount_status_cell.h"
#include "app/osd_grant.h"
#include "app/host_vitals.h"
#include "app/osd_route.h"
#include "app/option_cell.h"
#include "app/owner_cells.h"
#include "app/pad_grant.h"
#include "app/pad_route.h"
#include "app/doc_read_lane.h"
#include "app/evt_grant.h"
#include "app/evt_route.h"
#include "app/recents/ui_write_lane.h"
#include "app/rumble_levels.h"
#include "app/save_extent_cell.h"
#include "app/save_load_cell.h"
#include "app/save_state_attach.h"
#include "app/save_state_facts.h"
#include "app/sector_grant.h"
#include "app/sector_route.h"
#include "app/services_view.h"
#include "app/session_level.h"
#include "app/slot_occupancy.h"
#include "app/load_choice_ask.h"
#include "app/manifest_cell.h"
#include "app/uart_view.h"
#include "app/share_grant.h"
#include "app/switch_park.h"
#include "app/sys_grant.h"
#include "app/sys_route.h"
#include "app/uart_mode.h"
#include "boot_parts.h"
#include "cores/save_copy_level.h"
#include "ground.h"
#include "hal/pin_levels.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/diag_log.h"
#include "infra/xthread/polled.h"
#include "infra/xthread/telemetry.h"
#include "infra/xthread/wake_flag.h"
#include "open_verdict.h"
#include "os/epoll_set.h"
#include "proto/link/status_snapshot.h"
#include "proto/status_cell.h"
#include "reactor/core_state.h"
#include "reactor/frame_record.h"
#include "svc/disc/disc_read_service.h"
#include "svc/input/input_rules_cell.h"

namespace mister::fw {

struct DeviceWires {
    TASTY_SEAT_EXEMPT(boot);

    DeviceWires(const BootParts& plat, Ground& ground) noexcept;
    DeviceWires(const DeviceWires&) = delete;
    DeviceWires& operator=(const DeviceWires&) = delete;

    xthread::DiagLog diag_log_;
    std::optional<os::EpollSet> io_doorbells_;
    std::optional<os::EpollSet> main_doorbells_;

    app::SectorGrantCell sector_grant_{};
    app::SectorRouteCell sector_route_{};
    app::SectorLeaseCell sector_lease_{};

    app::EvtGrantCell evt_grant_{};
    app::EvtRouteCell evt_route_{};
    app::EvtLeaseCell evt_lease_{};

    app::DiskLaneGrantCell disk_grant_{};
    app::DiskLaneRouteCell disk_route_{};
    app::DiskLaneLeaseCell disk_lease_{};
    app::ShareGrantCell share_grant_{};
    app::OsdGrantCell osd_grant_{};
    app::OsdRouteCell osd_route_{};
    app::OsdLeaseCell osd_lease_{};
    app::SysGrantCell sys_grant_{};
    app::SysRouteCell sys_route_{};
    app::SysLeaseCell sys_lease_{};
    proto::link::StatusSnapshotCell status_snapshots_{};
    app::InfoNoticeCell info_notices_{};
    app::RumbleLevelsCell rumble_levels_{};
    app::PadGrantCell pad_grant_{};
    app::PadRouteCell pad_route_{};
    app::PadLeaseCell pad_lease_{};

    svc::disc::DiscReadService::GeomCell disc_geometry_{};
    svc::disc::DiscReadService::CountCell disc_counters_{};

    app::DiskRelay::RtKick rt_disk_kick_;
    app::DiskRelays disk_relays_;
    hal::PinLevelCell pin_levels_{};

    app::EventQueue<SeatTag::RT> events_{};
    app::EventQueue<SeatTag::Main> owner_events_{};
    static_assert(
        !std::is_same_v<decltype(events_), decltype(owner_events_)>,
        "the two EventQueues are one per producer seat and never interchangeable"
    );
    app::LinkTxChannel<SeatTag::Ui> ui_inbox_;
    app::IniCell ini_cell_{};

    app::VideoIniCell video_ini_cell_{};
    app::IniProblemsCell ini_problems_cell_{};
    app::CoreModeCell core_mode_cell_{};

    app::DisplayIdCell display_id_cell_{};
    app::BootcoreCell bootcore_cell_{};

    app::VideoPumpCells video_cells_{};

    app::VideoWireCells video_wire_cells_{};
    app::LinkRxChannel<SeatTag::Input> input_rx_;

    app::LinkTxChannel<SeatTag::Main> main_inbox_;
    app::FabricCell fabric_cell_{};
    app::SwitchPark switch_park_;
    app::LinkRxChannel<SeatTag::Main> main_rx_;
    app::OwnerCells owner_cells_;
    app::LinkRxChannel<SeatTag::Ui> ui_rx_;

    app::input::MenuKeyInbox menu_keys_;
    app::UartModeController::Handoffs uart_handoffs_;

    app::recents::UiWriteLane ui_writes_;

    app::DocReadLane doc_reads_;

    app::ConfigCell config_cell_{};

    svc::input::InputRulesCell input_rules_{};
    app::IdentityRecordCell identity_record_cell_{};
    app::ConfStrCell conf_str_cell_{};
    app::LadderStateCell ladder_cell_{};
    xthread::Telemetry<std::uint32_t, SeatTag::Diag> diag_ask_{};
    reactor::CoreState core_state_{};
    app::CheatBlobCell cheat_blob_{};
    app::SaveStateAttach::AskInbox save_state_asks_{xthread::Polled{}};
    app::SaveStateFactsCell save_state_facts_{};
    cores::SaveCopyCell save_copy_{};
    app::OsdMaskCell osd_mask_cell_{};
    app::MenuFocusCell menu_focus_cell_{};
    app::CheatCatalogCell cheat_catalog_{};
    app::CoreBay bay_{};
    app::BayReleasesCell bay_releases_{};
    app::MainLogLane main_log_lane_;
    app::FrameDemandCell frame_demand_{};
    app::CoreFrameCell core_frames_{};

    app::CmdFifoCell cmd_fifo_cell_{};

    reactor::FrameCell frame_cell_{};

    app::DiagCountersCell diag_counters;
    proto::StatusCell status;
    app::OptionCell option;
    app::ConfigValueCell config_value;
    app::MountStatusCell mount_status;
    app::SaveExtentCell save_extent;
    app::SaveLoadCell save_load;
    app::FileTxLevelCell file_tx_level;
    app::SessionLevelCell session_level;
    app::LinkSessionCells link_cells_{};

    app::HostVitalsChannel host_vitals;
    app::ServicesViewCell services_view{};

    app::SlotOccupancyCell slot_occupancy{};
    app::LoadChoiceCell load_choice{};
    app::UartViewCell uart_view{};
    app::ManifestCell manifest{};

    app::ApertureWindowMap<seat_owner::Main> window_map_;
    app::ApertureWindowMap<seat_owner::Io> io_window_map_;
    app::ApertureWindowMap<seat_owner::Ui> ui_window_map_;
    static_assert(
        !std::is_same_v<decltype(window_map_), decltype(io_window_map_)>
            && !std::is_same_v<decltype(window_map_), decltype(ui_window_map_)>
            && !std::is_same_v<decltype(io_window_map_), decltype(ui_window_map_)>,
        "one window map per mapping seat; no instance is shared between two"
    );

private:
    static std::optional<os::EpollSet> open_io_doorbells_(OpenVerdict& verdict) noexcept;
    static std::optional<os::EpollSet> open_main_doorbells_(OpenVerdict& verdict) noexcept;
};

}
