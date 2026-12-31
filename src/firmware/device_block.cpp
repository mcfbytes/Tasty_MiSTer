// SPDX-License-Identifier: GPL-3.0-or-later
#include "device_block.h"

#include <cerrno>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>

#include "app/block_fb_scanout.h"
#include "app/flat_save_servant.h"
#include "app/link_fb_scanout.h"
#include "app/sector_route.h"
#include "cores/disk_servant.h"
#include "cores/servant_factories.h"
#include "cores/servant_id.h"
#include "hal/board_regions.h"
#include "hal/boards_table.h"
#include "hal/thread_map.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "proto/link_op.h"
#include "seat_set.h"

namespace mister::fw {

using namespace mister;

std::optional<app::CmdFifo> DeviceBlock::open_cmd_fifo(
    const BootParts& plat,
    app::ICmdVerbSink& route
) noexcept {
    auto f = app::CmdFifo::open(plat.cmd_fifo_path, route, wires_.device.cmd_fifo_cell_);
    if (!f) {
        ground_.verdict.refuse("T-UI: CmdFifo::open", f.error());
        return std::nullopt;
    }
    return std::optional<app::CmdFifo>{std::in_place, std::move(*f)};
}

std::unique_ptr<hal::IFbScanout> DeviceBlock::choose_scanout(
    const BootParts& plat,
    app::VideoPump& video,
    const app::IOutputGeometry& output,
    xthread::WakeRef<SeatTag::Main> main_wake,
    OpenVerdict& verdict
) {
    const infra::OptRef<const hal::ScanoutLimits> limits = plat.video.scanout.limits();
    if (limits && plat.scanout_ask)
        return std::make_unique<app::BlockFbScanout>(*plat.scanout_ask, *limits, output, main_wake);
    if (limits)
        verdict.refuse("scan-out: no ask cell", Error{Errc::bridge_state, ERR_SITE(), 0});
    return std::make_unique<app::LinkFbScanout>(video.mode_sink(), plat.fpga_mem);
}

std::unique_ptr<reactor::FrameClock> DeviceBlock::open_frame_clock(
    const char* vsync_device,
    const os::IClock& clock,
    reactor::FrameCell& cell,
    OpenVerdict& verdict
) {
    std::unique_ptr<reactor::FrameClock> frame;
    if (vsync_device == nullptr) {
        std::fprintf(stderr, "mister: this board row names no vsync device: no T-FRAME\n");
        return frame;
    }
    auto fc = reactor::FrameClock::open(
        vsync_device,
        reactor::FrameClock::Wiring{.clock = clock, .cell = cell}
    );
    if (!fc) {
        std::fprintf(stderr, "mister: vsync device %s\n", vsync_device);
        verdict.refuse("T-FRAME: FrameClock::open", fc.error());
        return frame;
    }
    frame = std::move(*fc);
    return frame;
}

namespace {

constexpr proto::DiskProtocol kFloppyBays = proto::DiskProtocol::AmigaFloppy;
constexpr proto::DiskProtocol kDiscDrives = proto::DiskProtocol::AmigaCd;

DiskActCounters act_counters_of(app::DiskRelays& relays, proto::DiskProtocol protocol) noexcept {
    const infra::OptRef<app::DiskRelay> relay = relays.relay(protocol);
    if (!relay)
        return {};
    using Cell = infra::OptRef<const xthread::Counter>;
    return DiskActCounters{
        .acts = Cell{relay->acts_counter()},
        .lane = Cell{relay->lane_acts_counter()},
        .write_us = Cell{relay->lane_write_us_counter()},
        .play_us = Cell{relay->lane_play_us_counter()}
    };
}

infra::OptRef<const app::CaptureTallyCell> captures_of(
    app::DiskRelays& relays,
    proto::DiskProtocol protocol
) noexcept {
    const infra::OptRef<app::DiskRelay> relay = relays.relay(protocol);
    if (!relay)
        return {};
    return infra::OptRef<const app::CaptureTallyCell>{relay->capture_tally_cell()};
}

infra::OptRef<const app::DiskNoticeCell> notices_of(
    app::DiskRelays& relays,
    proto::DiskProtocol protocol
) noexcept {
    const infra::OptRef<app::DiskRelay> relay = relays.relay(protocol);
    if (!relay)
        return {};
    return infra::OptRef<const app::DiskNoticeCell>{relay->notice_cell()};
}

CdSources cd_sources_of(app::DiskRelays& relays, proto::DiskProtocol protocol) noexcept {
    const infra::OptRef<app::DiskRelay> relay = relays.relay(protocol);
    if (!relay)
        return {};
    return CdSources{
        .polls = infra::OptRef<const xthread::Counter>{relay->polls_counter()},
        .lent = infra::OptRef<const xthread::Counter>{relay->lent_counter()},
        .drive = infra::OptRef<const app::DriveTallyCell>{relay->drive_tally_cell()}
    };
}

}

DiagSampler::DeviceCells DeviceBlock::diag_sources(const BootParts& plat) noexcept {
    const app::OwnerCells& owner = wires_.device.owner_cells_;
    return DiagSampler::DeviceCells{
        .mgl_row0 = owner.counts.mgl_row0,
        .window_counts = owner.windows,
        .bay_counts = owner.bay_counts,
        .diag = wires_.device.diag_counters,
        .diag_ask = infra::OptRef<xthread::Telemetry<std::uint32_t, SeatTag::Diag>>{wires_.device
                                                                                        .diag_ask_},
        .ladder = infra::OptRef<const app::LadderStateCell>{wires_.device.ladder_cell_},
        .sess =
            {.pause_expiries = owner.counts.pause_expiries,
             .recover_polls = owner.counts.recover_polls,
             .save_write_failures = owner.counts.save_write_failures,
             .fallbacks = owner.counts.fallbacks,
             .ini_write_failures = owner.counts.settings_write_failed},
        .doorbell = owner.counts.doorbell,
        .round_timing = plat.round_timer.cell(),
        .round_traces = plat.round_timer.traces(),

        .frames = vsync_cell_(),
        .screenshots = capture_.parts().shots,
        .sector_route = infra::OptRef<const app::SectorRouteCell>{wires_.device.sector_route_},
        .osd_route = infra::OptRef<const app::OsdRouteCell>{wires_.device.osd_route_},
        .sys_route = infra::OptRef<const app::SysRouteCell>{wires_.device.sys_route_},
        .sector_lease = infra::OptRef<const app::SectorLeaseCell>{wires_.device.sector_lease_},
        .osd_lease = infra::OptRef<const app::OsdLeaseCell>{wires_.device.osd_lease_},
        .sys_lease = infra::OptRef<const app::SysLeaseCell>{wires_.device.sys_lease_},
        .io_pass = infra::OptRef<const svc::IoPassCell>{disc_io_.parts().io_pass},
        .pad_route = infra::OptRef<const app::PadRouteCell>{wires_.device.pad_route_},
        .pad_lease = infra::OptRef<const app::PadLeaseCell>{wires_.device.pad_lease_},
        .main_log = infra::OptRef<app::MainLogLane>{wires_.device.main_log_lane_},
        .carriers =
            {.floppy = act_counters_of(wires_.device.disk_relays_, kFloppyBays),
             .ide = act_counters_of(wires_.device.disk_relays_, proto::DiskProtocol::Ide),
             .bus = act_counters_of(wires_.device.disk_relays_, proto::DiskProtocol::IsaBus),
             .stage = infra::OptRef<const app::StageRouteCell>{owner.stage_route},
             .captures = captures_of(wires_.device.disk_relays_, proto::DiskProtocol::Ide)},
        .cd_drives = cd_sources_of(wires_.device.disk_relays_, kDiscDrives),
        .disk_route = infra::OptRef<const app::DiskLaneRouteCell>{wires_.device.disk_route_},
        .save_stages = infra::OptRef<const svc::SaveStageCell>{wires_.disc.save_stage_cell_},
    };
}

DiagSampler::Services DeviceBlock::diag_services() noexcept {
    const InputBlock::Parts in = input_.parts();
    const CaptureBlock::Parts cap = capture_.parts();

    const bool input_opened = in.sample.has_value();
    return DiagSampler::Services{
        .frame_source = cap.source,
        .input_sample = in.sample,
        .input_build = input_opened ? infra::OptRef<app::input::InputBuild>{in.build}
                                    : infra::OptRef<app::input::InputBuild>{},
        .pad_lights = input_opened ? infra::OptRef<app::input::PadLights>{in.pad_lights}
                                   : infra::OptRef<app::input::PadLights>{},
        .prefetch = disc_io_.prefetch_open()
            ? infra::OptRef<const svc::disc::PrefetchWires>{disc_io_.prefetch()}
            : infra::OptRef<const svc::disc::PrefetchWires>{},
    };
}

constexpr bool serves_pause(SeatTag seat) noexcept {
    for (const SeatTag latched : xthread::PauseLatches::kSeats) {
        if (latched == seat)
            return true;
    }
    return false;
}

template <class... Rows>
consteval bool owners_park(SeatList<Rows...>, const hal::ThreadMap& m) {
    return (
        (hal::seat_of(m, Rows::seat).seat_policy.ddr != hal::DdrMapping::Owner
         || serves_pause(Rows::seat))
        && ...
    );
}

static_assert(
    hal::every_thread_map([](const hal::ThreadMap& m) { return owners_park(SeatMainList{}, m); }),
    "every DdrMapping::Owner seat has a row in PauseLatches"
);

consteval bool receipt_seats_serve_pause() {
    for (const SeatTag receipt : hal::kReceiptPauseSeats) {
        if (!serves_pause(receipt))
            return false;
    }
    return true;
}

static_assert(
    receipt_seats_serve_pause(),
    "every PauseEdge::Receipt seat has a row in PauseLatches"
);

DeviceBlock::DeviceBlock(const BootParts& plat, app::IStopSignal& stop,
                         const Parts::Frontend& front, Ground& ground, mister::fw::Wires& wires)
    : ground_{ground}, wires_{wires},
      uart_handoffs_{infra::opt_ref_of(front.grants_uart ? &wires.device.uart_handoffs_ : nullptr)},
      hdmi_level_{wires.device.pin_levels_},
      link_router_{wires.device.main_rx_, wires.device.ui_rx_, wires.device.input_rx_},
      cheat_link_{wires.device.cheat_blob_, wires.device.link_cells_.tx_digest},
      board_reset_{plat.bridges}, input_{InputWiring{
                                      .plat = plat,
                                      .wires = wires.input,
                                      .diag = wires.device.diag_log_,
                                      .edge_reset = ground.wakes.edge_reset,
                                      .hotplug = ground.wakes.hotplug,
                                      .input_ctrl = ground.wakes.input_ctrl,
                                      .input_wake = ground.wakes.input_wake,
                                      .stops = ground.stops,
                                      .disk_activity = ground.wakes.disk_activity,
                                      .router = link_router_,
                                      .input_rx = wires.device.input_rx_,
                                      .menu_keys = wires.device.menu_keys_,
                                      .rumble_levels = wires.device.rumble_levels_,
                                      .pad_grant = wires.device.pad_grant_,
                                      .pad_route = wires.device.pad_route_,
                                      .pad_lease = wires.device.pad_lease_,
                                      .input_rules = wires.device.input_rules_,
                                      .core_frames = wires.device.core_frames_,
                                      .options = wires.device.option,
                                      .status = wires.device.status,
                                      .clock = ground.clock,
                                      .verdict = ground.verdict,
                                      .launcher_state = front.launcher_state,
                                      .launcher_keys = front.launcher_keys,
                                  }},
      video_pump_{
          plat.vfs,
          ground.clock,
          plat.video,
          {},
          hdmi_level_,
          app::VideoPump::Wiring{
              .activity = input_.parts().activity,
              .gates = input_.parts().gates,
              .link_tx = wires.device.ui_inbox_,
              .video_ini = wires.device.video_ini_cell_,
              .core_mode = wires.device.core_mode_cell_,
              .cells = wires.device.video_cells_,
              .wire_cells = wires.device.video_wire_cells_,
              .pixel_pll = plat.pixel_pll,
              .pixel_clock = plat.pixel_clock_reach,
              .writes = infra::OptRef<app::recents::UiWriteLane>{wires.device.ui_writes_},
              .display_id = infra::OptRef<app::DisplayIdCell>{wires.device.display_id_cell_},
          }},
      fixed_output_(app::FixedOutputGeometry::of(plat.video.output)),
      scanout_(choose_scanout(plat, video_pump_, app::output_geometry(fixed_output_, video_pump_),
                              ground.wakes.main_wake, ground.verdict)),
      frame_(open_frame_clock(plat.video.vsync_device, ground.clock, wires.device.frame_cell_,
                              ground.verdict)),
      pcm_{plat, ground, wires.pcm}, disc_io_{DiscIoWiring{
                                                  .plat = plat,
                                                  .wires = wires.disc,
                                                  .clock = ground.clock,
                                                  .io_wake = ground.wakes.io_wake,
                                                  .stops = ground.stops,
                                                  .io_pause = wires.pauses.io(),
                                                  .prefetch_pause = wires.pauses.prefetch(),
                                                  .input_ctrl = ground.wakes.input_ctrl,
                                                  .io_doorbells = io_doorbell_set_(),
                                                  .disk_relays = wires.device.disk_relays_,
                                                  .geometry = wires.device.disc_geometry_,
                                                  .counters = wires.device.disc_counters_,
                                                  .sector_grant = wires.device.sector_grant_,
                                                  .sector_route = wires.device.sector_route_,
                                                  .sector_lease = wires.device.sector_lease_,
                                                  .evt_grant = wires.device.evt_grant_,
                                                  .evt_route = wires.device.evt_route_,
                                                  .evt_lease = wires.device.evt_lease_,
                                                  .disk_grant = wires.device.disk_grant_,
                                                  .disk_route = wires.device.disk_route_,
                                                  .disk_lease = wires.device.disk_lease_,
                                                  .sys_grant = wires.device.sys_grant_,
                                                  .sys_route = wires.device.sys_route_,
                                                  .sys_lease = wires.device.sys_lease_,
                                                  .share_grant = wires.device.share_grant_,
                                                  .status = wires.device.status_snapshots_,
                                                  .info = wires.device.info_notices_,
                                                  .rumble = wires.device.rumble_levels_,
                                                  .io_windows = wires.device.io_window_map_,
                                              },
                                              ground.verdict},
      capture_{plat, wires.device.video_cells_.geometry, wires.capture, ground.verdict},
      surface_{wires.device.osd_grant_, wires.device.osd_route_, wires.device.osd_lease_,
               wires.surface},
      video_wire_{
          app::VideoWire::Wiring{.cells = wires.device.video_wire_cells_, .replies = link_router_}},

      session_{
          plat.link,
          plat.link,
          plat.link,
          plat.link_standing,
          wires.device.events_,
          app::SessionSeats{
              .video = video_wire_,
              .rumble_players = input_.parts().rumble_players,
              .osd = surface_.wire(),
              .link_inbox = wires.device.main_inbox_,
              .link_rx = wires.device.main_rx_,
              .fabric_cell = wires.device.fabric_cell_,
              .switch_park = wires.device.switch_park_,
              .config_cell = wires.device.config_cell_,
              .identity_record_cell = wires.device.identity_record_cell_,
              .diag_cell = wires.device.diag_counters,
              .status_cell = wires.device.status,
              .option_cell = wires.device.option,
              .config_value_cell = wires.device.config_value,
              .mount_status_cell = wires.device.mount_status,
              .save_extent_cell = wires.device.save_extent,
              .save_load_cell = wires.device.save_load,
              .file_tx_level_cell = wires.device.file_tx_level,
              .session_level_cell = wires.device.session_level,
              .cells = wires.device.link_cells_,
              .ui_inbox = wires.device.ui_inbox_,
              .input_inbox = input_.parts().inbox,
              .router = link_router_,
              .diag_ask =
                  infra::OptRef<const xthread::Telemetry<std::uint32_t, SeatTag::Diag>>{
                      wires.device.diag_ask_},
              .pin_levels = wires.device.pin_levels_,
              .main_wake = ground.wakes.main_wake,
              .exec = plat.exec,
              .core_state = wires.device.core_state_,
              .clock = ground.clock,

              .input_emitter = input_.parts().emit.emitter(),

              .log_lane = plat.rt_lane,
              .cheats = cheat_link_,
              .bay = wires.device.bay_,
              .bay_releases = wires.device.bay_releases_,
              .vfs = infra::OptRef<const svc::Vfs>{plat.vfs},
              .uart_handoffs = uart_handoffs_,
              .doorbells = plat.doorbells,
              .board_link = infra::OptRef<hal::IBoardLink>{plat.link},
              .fpga_mem = plat.fpga_mem,
              .aperture_node = plat.aperture_node,
              .lw_window = plat.lw_window,
              .doorbell_nodes = plat.doorbell_nodes,
              .doorbell_cpus = hal::cpus_off_rt(plat.threads),
              .status_snapshots =
                  infra::OptRef<const proto::link::StatusSnapshotCell>{
                      wires.device.status_snapshots_},

              .storage_channel = infra::OptRef<proto::IStorageChannel>{wires.disc.storage_},
              .slot_desk = infra::OptRef<proto::SlotDesk>{wires.disc.slot_doors_.desk()},
              .disk_activity = infra::OptRef<xthread::WakeFlag>{ground.wakes.disk_activity},
              .remount = infra::OptRef<cores::RemountCell>{wires.disc.remount_cell_},
              .mount_reads = infra::OptRef<cores::MountReadsCell>{wires.disc.mount_reads_cell_},
              .mount_refusals =
                  infra::OptRef<svc::MountRefusalCell>{wires.disc.mount_refusal_cell_},
              .save_keeper = infra::OptRef<svc::SaveStageKeeper>{disc_io_.parts().save_keeper},

              .board_ops = {.stop = infra::OptRef<app::IStopSignal>{stop}},
              .save_copy = infra::OptRef<const cores::SaveCopyCell>{wires.device.save_copy_},
              .services = services_(),
              .osd_mask_cell = infra::OptRef<app::OsdMaskCell>{wires.device.osd_mask_cell_},
              .wheel_players =
                  infra::OptRef<const app::input::WheelPlayersCell>{input_.parts().wheel_players},
          }
              .parts()},
      bitstream_{plat.programmer, plat.bridges, plat.vfs, plat.program_chunk},
      nic_{plat.regions,  plat.fpga_mem,      plat.aperture_node, ground.wakes.nic_wake,
           ground.stops,  wires.pauses.nic(), wires.nic,          ground.clock,
           ground.verdict},
      owner_{wires.device.switch_park_,
             app::OwnerBorrows{
                 .inbox = wires.device.main_inbox_,
                 .rx = wires.device.main_rx_,
                 .owner_events = wires.device.owner_events_,
                 .main_wake = ground.wakes.main_wake,
                 .main_doorbells = main_doorbell_set_(),
                 .io_wake = ground.wakes.io_wake,
                 .pauses = wires.pauses,
                 .cells = wires.device.owner_cells_,

                 .ops = {.reset = infra::OptRef<app::IBoardReset>{board_reset_}},
                 .boot_handoff = plat.boot_page,
                 .programmer = bitstream_,
                 .fabric_cell = wires.device.fabric_cell_,
                 .aperture = plat.fpga_mem,
                 .ocram_window = plat.ocram_window,
                 .ocram_platform = plat.ocram_platform,
                 .pin_levels = wires.device.pin_levels_,
                 .clock = ground.clock,
                 .link_standing = plat.link_standing,

                 .teardown_picture = plat.video.scanout.block()
                                         ? proto::LinkOp::TeardownPicture::Leave
                                         : proto::LinkOp::TeardownPicture::Blank,
                 .link_lender = plat.link_lender,
                 .lw_reach = plat.lw_reach,
                 .vfs = plat.vfs,
                 .window_map = wires.device.window_map_,
                 .status_cell = wires.device.status,
                 .mount_status_cell = wires.device.mount_status,
                 .save_extent_cell = wires.device.save_extent,
                 .save_load_cell = wires.device.save_load,
                 .remount_cell = wires.disc.remount_cell_,
                 .mount_reads_cell = wires.disc.mount_reads_cell_,
                 .mount_refusal_cell = wires.disc.mount_refusal_cell_,
                 .file_tx_level_cell = wires.device.file_tx_level,
                 .session_level_cell = wires.device.session_level,
                 .save_state_asks = wires.device.save_state_asks_,
                 .save_state_facts = wires.device.save_state_facts_,
                 .save_stages = {.orders = wires.disc.save_stage_orders_,
                                 .report = wires.disc.save_stage_cell_},
                 .ui_write_marks = wires.device.ui_writes_.marks(),
                 .disc_geometry =
                     infra::OptRef<const svc::disc::DiscReadService::GeomCell>{
                         wires.device.disc_geometry_},
                 .config_cell = wires.device.config_cell_,
                 .ini_cell = wires.device.ini_cell_,
                 .video_ini_cell = wires.device.video_ini_cell_,
                 .ini_problems_cell = wires.device.ini_problems_cell_,
                 .core_mode_cell = wires.device.core_mode_cell_,
                 .identity_record_cell = wires.device.identity_record_cell_,
                 .conf_str_cell = wires.device.conf_str_cell_,
                 .cheat_catalog_cell = wires.device.cheat_catalog_,
                 .ladder_cell = wires.device.ladder_cell_,
                 .option_cell = wires.device.option,
                 .launcher_demand = front.launcher_demand,
                 .launcher_wake = front.launcher_wake,
                 .stdout_routing = true,
                 .osd_mask_cell = wires.device.osd_mask_cell_,
                 .menu_focus_cell = wires.device.menu_focus_cell_,
                 .config_value_cell = wires.device.config_value,
                 .share_grant = wires.device.share_grant_,
                 .nic = nic_.inbox(),
                 .nic_setup = nic_.setup_cell(),
                 .log_lane = wires.device.main_log_lane_,
                 .companion_binds = wires.pcm.companion_.binds,
                 .servant_settled = wires.pcm.companion_.settled,
                 .save_owners = wires.pcm.companion_.save_owners,
                 .services_view = wires.device.services_view,
                 .slot_occupancy = wires.device.slot_occupancy,
                 .bootcore = wires.device.bootcore_cell_,
                 .display_id = wires.device.display_id_cell_,
                 .load_choice = wires.device.load_choice,
                 .uart_view = wires.device.uart_view,
                 .manifest = wires.device.manifest,
                 .input_rules = wires.device.input_rules_,
                 .held_keys = infra::OptRef<const app::input::HeldKeysCell>{wires.input.held_keys_},
                 .bay = wires.device.bay_,
                 .bay_releases = wires.device.bay_releases_,
                 .core_terms = session_.core_terms(),
                 .sectors = app::CoreBuilder::SectorCells{.grant = wires.device.sector_grant_,
                                                          .route = wires.device.sector_route_,
                                                          .lease = wires.device.sector_lease_,
                                                          .wake = ground.wakes.io_wake},
                 .evts =
                     app::CoreBuilder::EvtCells{
                         .grant = wires.device.evt_grant_,
                         .lease = wires.device.evt_lease_,
                         .wake = ground.wakes.io_wake,
                         .pump = infra::OptRef<app::EvtPump>{disc_io_.parts().evt_pump}},
                 .osds = app::CoreBuilder::OsdCells{.grant = wires.device.osd_grant_,
                                                    .lease = wires.device.osd_lease_},
                 .sys = app::CoreBuilder::SysCells{.grant = wires.device.sys_grant_,
                                                   .route = wires.device.sys_route_,
                                                   .lease = wires.device.sys_lease_,
                                                   .wake = ground.wakes.io_wake},
                 .pads = app::CoreBuilder::PadCells{.grant = wires.device.pad_grant_,
                                                    .lease = wires.device.pad_lease_,
                                                    .wake = ground.wakes.input_ctrl},
                 .disks = app::CoreBuilder::DiskCells{.grant = wires.device.disk_grant_,
                                                      .route = wires.device.disk_route_,
                                                      .lease = wires.device.disk_lease_,
                                                      .wake = ground.wakes.io_wake}}
                 .link()},
      frame_counter_{app::CoreFrameCounter::Wiring{
          .clock = ground.clock,
          .demand = infra::OptRef<const app::FrameDemandCell>{wires.device.frame_demand_},
          .out = infra::OptRef<app::CoreFrameCell>{wires.device.core_frames_}}} {

    const app::RunPolicy& policy = front.policy;
    video_pump_.apply_run_policy(policy);
    owner_.apply_run_policy(policy);
    pcm_.install_servants();
}

DeviceBlock::Parts DeviceBlock::parts() noexcept {
    const InputBlock::Parts in = input_.parts();
    return Parts{
        .ground = ground_,
        .wires =
            {.diag = wires_.device.diag_log_,
             .clock = ground_.clock,
             .main_wake = ground_.wakes.main_wake,
             .main_stop = ground_.wakes.main_stop,
             .ui_wake = ground_.wakes.ui_wake,
             .io_wake = ground_.wakes.io_wake,
             .ui_writes = wires_.device.ui_writes_,
             .doc_reads = wires_.device.doc_reads_,
             .ui_inbox = wires_.device.ui_inbox_,
             .ui_requests = wires_.device.owner_cells_.ui_requests,
             .video = video_pump_,
             .scanout = *scanout_,
             .output = output_geometry(),
             .key_focus = in.key_focus,
             .core_input = in.core_input,
             .joymap = in.joymap,
             .device_roster = wires_.input.device_roster_,
             .players_reset = wires_.input.players_reset_,
             .bt_idle = wires_.input.bt_idle_,
             .input_notice = wires_.input.input_notice_,
             .menu_keys = wires_.device.menu_keys_,
             .osd = surface_.wire(),
             .events = wires_.device.events_,
             .owner_events = wires_.device.owner_events_,
             .frames = frame_counter_,
             .input_emit = in.emit,
             .vsync = vsync_cell_(),
             .main_doorbells = main_doorbell_set_(),
             .status = wires_.device.status,
             .option = wires_.device.option,
             .config_value = wires_.device.config_value,
             .host_vitals = wires_.device.host_vitals,
             .services_view = wires_.device.services_view,
             .slot_occupancy = wires_.device.slot_occupancy,
             .bootcore = wires_.device.bootcore_cell_,
             .load_choice = wires_.device.load_choice,
             .uart_view = wires_.device.uart_view,
             .manifest = wires_.device.manifest,
             .diag_counters = wires_.device.diag_counters},
        .cells =
            {.video = wires_.device.video_cells_,
             .video_wire = wires_.device.video_wire_cells_,
             .link = wires_.device.link_cells_,
             .owner = wires_.device.owner_cells_,
             .config = wires_.device.config_cell_,
             .conf_str = wires_.device.conf_str_cell_,
             .cheat_blob = wires_.device.cheat_blob_,
             .cheat_catalog = wires_.device.cheat_catalog_,
             .states_asks = wires_.device.save_state_asks_,
             .states_facts = wires_.device.save_state_facts_,
             .save_copy = wires_.device.save_copy_,
             .io_windows = wires_.device.io_window_map_,
             .ui_windows = wires_.device.ui_window_map_,
             .frame_demand = wires_.device.frame_demand_,
             .core_frames = wires_.device.core_frames_,
             .ini = wires_.device.ini_cell_,
             .ini_problems = wires_.device.ini_problems_cell_,
             .disk_activity = ground_.wakes.disk_activity,
             .menu_focus = wires_.device.menu_focus_cell_,
             .info_notices = wires_.device.info_notices_,
             .disk_notices = notices_of(wires_.device.disk_relays_, kFloppyBays),
             .cart_notices = pcm_.parts().mailbox.notice_cell(),
             .tape = pcm_.parts().mailbox.tape_cell(),
             .nic_status = wires_.nic.status_,
             .cd_tally = cd_sources_of(wires_.device.disk_relays_, kDiscDrives).drive},
        .session = {.owner = owner_},
    };
}

infra::OptRef<app::UartModeController::Handoffs> DeviceBlock::uart_handoffs() noexcept {
    return uart_handoffs_;
}

infra::OptRef<const reactor::FrameCell> DeviceBlock::vsync_cell_() noexcept {
    return frame_ ? infra::OptRef<const reactor::FrameCell>{wires_.device.frame_cell_}
                  : infra::OptRef<const reactor::FrameCell>{};
}

infra::OptRef<const os::EpollSet> DeviceBlock::main_doorbell_set_() noexcept {
    return wires_.device.main_doorbells_
        ? infra::OptRef<const os::EpollSet>{*wires_.device.main_doorbells_}
        : infra::OptRef<const os::EpollSet>{};
}

infra::OptRef<const os::EpollSet> DeviceBlock::io_doorbell_set_() noexcept {
    return wires_.device.io_doorbells_
        ? infra::OptRef<const os::EpollSet>{*wires_.device.io_doorbells_}
        : infra::OptRef<const os::EpollSet>{};
}

app::LinkSessionParts::Services DeviceBlock::services_() noexcept {
    const PcmBlock::Parts pcm = pcm_.parts();
    return disc_io_.services(pcm.feeder, pcm.mailbox, wires_.device.disk_relays_);
}

void DeviceBlock::open_wires(const BootParts& plat) noexcept {
    if (auto o = wires_.device.diag_log_.open(plat.diag_path); !o) {
        ground_.verdict.refuse("diag sink: DiagLog::open", o.error());
    }
    wires_.device.diag_log_.set_echo_stderr(true);
}

std::optional<reactor::FrameMain> DeviceBlock::make_frame_main(const MainCx& cx) noexcept {
    return ::mister::fw::make_frame_main(frame_.get(), cx);
}

std::optional<app::input::InputMain> DeviceBlock::make_input_main(const MainCx& cx) noexcept {
    return input_.make_main(cx);
}

std::optional<app::pcm::PcmMain> DeviceBlock::make_pcm_main(const MainCx& cx) noexcept {
    return pcm_.make_main(cx);
}

std::optional<svc::disc::PrefetchMain> DeviceBlock::make_prefetch_main(const MainCx& cx) noexcept {
    return disc_io_.make_prefetch_main(cx);
}

std::optional<svc::IoMain> DeviceBlock::make_io_main(
    const MainCx& cx,
    const IoRiders& riders
) noexcept {
    return disc_io_.make_io_main(cx, riders);
}

std::optional<svc::NicMain> DeviceBlock::make_nic_main(const MainCx& cx) noexcept {
    return nic_.make_nic_main(cx);
}

void DeviceBlock::seat_boot_cookie(const BootParts& plat) noexcept {
    if (const auto page = plat.boot_page) {
        owner_.set_boot_cookie(proto::MemSizeCookie::of(page->boot_cookie()));
    }
}

}
