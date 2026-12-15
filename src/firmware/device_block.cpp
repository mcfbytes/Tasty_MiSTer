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
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "reactor/notifier.h"
#include "seat_set.h"

namespace mister::fw {

using namespace mister;

std::optional<app::CmdFifo> DeviceBlock::open_cmd_fifo(
    const BootParts& plat,
    app::ICmdVerbSink& route
) noexcept {
    auto f = app::CmdFifo::open(plat.cmd_fifo_path, route);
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
    xthread::WakeFlag& main_wake,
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
    OpenVerdict& verdict
) {
    std::unique_ptr<reactor::FrameClock> frame;
    if (vsync_device == nullptr) {
        std::fprintf(stderr, "mister: this board row names no vsync device: no T-FRAME\n");
        return frame;
    }
    auto fc = reactor::FrameClock::open(vsync_device, reactor::FrameClock::Wiring{.clock = clock});
    if (!fc) {
        std::fprintf(stderr, "mister: vsync device %s\n", vsync_device);
        verdict.refuse("T-FRAME: FrameClock::open", fc.error());
        return frame;
    }
    frame = std::move(*fc);
    return frame;
}

DiagSampler::DeviceCells DeviceBlock::diag_sources(const BootParts& plat) noexcept {
    const app::SessionOwner::Diagnostics diag = owner_.diagnostics();
    return DiagSampler::DeviceCells{
        .mgl_row0 = diag.tally.mgl_row0,
        .window_counts = diag.windows,
        .bay_counts = owner_.core_builder().counts_cell(),
        .diag = wires_.device.diag_counters,
        .diag_ask = infra::OptRef<xthread::Telemetry<std::uint32_t, SeatTag::Diag>>{wires_.device
                                                                                        .diag_ask_},
        .ladder = infra::OptRef<const app::LadderStateCell>{wires_.device.ladder_cell_},
        .sess =
            {.pause_expiries = diag.pause_expiries,
             .recover_polls = diag.recover_polls,
             .save_write_failures = diag.tally.save_write_failures,
             .fallbacks = diag.fallbacks,
             .ini_write_failures = diag.tally.settings_write_failed},
        .doorbell = diag.doorbell,
        .round_timing = plat.round_timer.cell(),
        .round_traces = plat.round_timer.traces(),

        .frames = infra::opt_ref_of(frame_ != nullptr ? &frame_->frame_cell() : nullptr),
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
    };
}

DiagSampler::Services DeviceBlock::diag_services() noexcept {
    const InputBlock::Parts in = input_.parts();
    const CaptureBlock::Parts cap = capture_.parts();

    const bool input_opened = in.pipeline.has_value();
    return DiagSampler::Services{
        .frame_source = cap.source,
        .input_sample = input_opened
            ? infra::OptRef<const app::input::InputSample>{in.pipeline->sample()}
            : infra::OptRef<const app::input::InputSample>{},
        .input_build = input_opened ? infra::OptRef<app::input::InputBuild>{in.build}
                                    : infra::OptRef<app::input::InputBuild>{},
        .prefetch = disc_io_.prefetch_open()
            ? infra::OptRef<const svc::disc::ChdPrefetch>{disc_io_.prefetch()}
            : infra::OptRef<const svc::disc::ChdPrefetch>{},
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

void DeviceBlock::serve_pauses(infra::SeatSet live) noexcept {
    owner_.serve_pauses(threads_, live);
}

DeviceBlock::DeviceBlock(const BootParts& plat, app::IStopSignal& stop,
                         const Parts::Frontend& front, Ground& ground, mister::fw::Wires& wires)
    : ground_{ground}, threads_(plat.threads), wires_{wires},
      uart_handoffs_{
          infra::opt_ref_of(front.grants_uart ? &wires_.device.uart_handoffs_ : nullptr)},
      hdmi_level_{wires_.device.pin_levels_},
      link_router_{wires_.device.main_rx_, wires_.device.ui_rx_, wires_.device.input_rx_},
      cheat_link_{wires_.device.cheat_blob_}, board_reset_{plat.bridges},
      input_{InputWiring{
          .plat = plat,
          .wires = wires_.input,
          .diag = wires_.device.diag_log_,
          .edge_reset = ground_.wakes.edge_reset,
          .hotplug = ground_.wakes.hotplug,
          .input_ctrl = ground_.wakes.input_ctrl,
          .input_wake = ground_.wakes.input_wake,
          .disk_activity = ground_.wakes.disk_activity,
          .router = link_router_,
          .input_rx = wires_.device.input_rx_,
          .menu_keys = wires_.device.menu_keys_,
          .rumble_levels = wires_.device.rumble_levels_,
          .pad_grant = wires_.device.pad_grant_,
          .pad_route = wires_.device.pad_route_,
          .pad_lease = wires_.device.pad_lease_,
          .input_rules = wires_.device.input_rules_,
          .core_frames = wires_.device.core_frames_,
          .clock = ground_.clock,
          .verdict = ground_.verdict,
          .launcher_state = front.launcher_state,
          .launcher_keys = front.launcher_keys,
      }},
      video_pump_{
          plat.vfs,
          ground_.clock,
          plat.video,
          {},
          hdmi_level_,
          app::VideoPump::Wiring{
              .activity = input_.parts().activity,
              .gates = input_.parts().gates,
              .link_tx = wires_.device.ui_inbox_,
              .replies = link_router_,
              .video_ini = wires_.device.video_ini_cell_,
              .core_mode = wires_.device.core_mode_cell_,
              .pixel_pll = plat.pixel_pll,
              .writes = infra::OptRef<app::recents::UiWriteLane>{wires_.device.ui_writes_},
              .display_id = infra::OptRef<app::DisplayIdCell>{wires_.device.display_id_cell_},
          }},
      fixed_output_(app::FixedOutputGeometry::of(plat.video.output)),
      scanout_(choose_scanout(plat, video_pump_, app::output_geometry(fixed_output_, video_pump_),
                              ground_.wakes.main_wake, ground_.verdict)),
      frame_(open_frame_clock(plat.video.vsync_device, ground_.clock, ground_.verdict)),
      pcm_{plat, ground_, wires_.pcm}, disc_io_{DiscIoWiring{
                                                    .plat = plat,
                                                    .wires = wires_.disc,
                                                    .clock = ground_.clock,
                                                    .io_wake = ground_.wakes.io_wake,
                                                    .io_pause = wires_.pauses.io(),
                                                    .prefetch_pause = wires_.pauses.prefetch(),
                                                    .input_ctrl = ground_.wakes.input_ctrl,
                                                    .io_doorbells = io_doorbell_set_(),
                                                    .disk_relays = wires_.device.disk_relays_,
                                                    .geometry = wires_.device.disc_geometry_,
                                                    .counters = wires_.device.disc_counters_,
                                                    .sector_grant = wires_.device.sector_grant_,
                                                    .sector_route = wires_.device.sector_route_,
                                                    .sector_lease = wires_.device.sector_lease_,
                                                    .sys_grant = wires_.device.sys_grant_,
                                                    .sys_route = wires_.device.sys_route_,
                                                    .sys_lease = wires_.device.sys_lease_,
                                                    .share_grant = wires_.device.share_grant_,
                                                    .status = wires_.device.status_snapshots_,
                                                    .info = wires_.device.info_notices_,
                                                    .rumble = wires_.device.rumble_levels_,
                                                },
                                                ground_.verdict},
      capture_{plat, video_pump_.geometry_cell(), wires_.capture, ground_.verdict},
      surface_{wires_.device.osd_grant_, wires_.device.osd_route_, wires_.device.osd_lease_,
               wires_.surface},

      session_{
          plat.link,
          plat.link,
          plat.link,
          plat.link_standing,
          wires_.device.events_,
          app::SessionSeats{
              .video = video_pump_.wire(),
              .rumble_players = input_.parts().rumble_players,
              .osd = surface_.wire(),
              .link_inbox = wires_.device.main_inbox_,
              .link_rx = wires_.device.main_rx_,
              .fabric_cell = wires_.device.fabric_cell_,
              .switch_park = wires_.device.switch_park_,
              .config_cell = wires_.device.config_cell_,
              .identity_record_cell = wires_.device.identity_record_cell_,
              .diag_cell = wires_.device.diag_counters,
              .status_cell = wires_.device.status,
              .option_cell = wires_.device.option,
              .config_value_cell = wires_.device.config_value,
              .mount_status_cell = wires_.device.mount_status,
              .save_extent_cell = wires_.device.save_extent,
              .file_tx_level_cell = wires_.device.file_tx_level,
              .ui_inbox = wires_.device.ui_inbox_,
              .input_inbox = input_.parts().inbox,
              .router = link_router_,
              .diag_ask =
                  infra::OptRef<const xthread::Telemetry<std::uint32_t, SeatTag::Diag>>{
                      wires_.device.diag_ask_},
              .unbound_discs = wires_.device.unbound_discs_.service,
              .pin_levels = wires_.device.pin_levels_,
              .main_wake = ground_.wakes.main_wake,
              .exec = plat.exec,
              .core_state = wires_.device.core_state_,
              .clock = ground_.clock,

              .input_emitter = input_.parts().emit.emitter(),

              .log_lane = plat.rt_lane,
              .cheats = cheat_link_,
              .bay = wires_.device.bay_,
              .bay_releases = wires_.device.bay_releases_,
              .vfs = infra::OptRef<const svc::Vfs>{plat.vfs},
              .uart_handoffs = uart_handoffs_,
              .doorbells = plat.doorbells,
              .ocram_run = plat.ocram_run,
              .board_link = infra::OptRef<hal::IBoardLink>{plat.link},
              .fpga_mem = plat.fpga_mem,
              .aperture_node = plat.aperture_node,
              .lw_window = plat.lw_window,
              .doorbell_nodes = plat.doorbell_nodes,
              .doorbell_cpus = hal::cpus_off_rt(plat.threads),
              .status_snapshots =
                  infra::OptRef<const proto::link::StatusSnapshotCell>{
                      wires_.device.status_snapshots_},

              .storage_channel = infra::OptRef<proto::IStorageChannel>{disc_io_.parts().storage},
              .lamp = plat.disk_lamp,
              .disk_activity = infra::OptRef<xthread::WakeFlag>{ground_.wakes.disk_activity},
              .remount = infra::OptRef<cores::RemountCell>{disc_io_.parts().remount},
              .mount_reads = infra::OptRef<cores::MountReadsCell>{disc_io_.parts().mount_reads},

              .board_ops = {.stop = infra::OptRef<app::IStopSignal>{stop}},
              .save_copy = infra::OptRef<const cores::SaveCopyCell>{wires_.device.save_copy_},
              .services = services_(),
              .osd_mask_cell = infra::OptRef<app::OsdMaskCell>{wires_.device.osd_mask_cell_},
          }
              .parts()},
      bitstream_{plat.programmer, plat.bridges, plat.vfs, plat.program_chunk},
      window_map_{plat.aperture_node}, ui_window_map_{plat.aperture_node},
      nic_{plat.regions, ground_.wakes.nic_wake, wires_.pauses.nic(), wires_.nic, ground_.verdict},
      owner_{wires_.device.switch_park_,
             app::SessionOwner::Link{
                 .crossings = {.inbox = wires_.device.main_inbox_,
                               .rx = wires_.device.main_rx_,
                               .owner_events = wires_.device.owner_events_,
                               .main_wake = ground_.wakes.main_wake,
                               .main_doorbells = main_doorbell_set_(),
                               .io_wake = infra::OptRef<xthread::WakeFlag>{ground_.wakes.io_wake},
                               .pauses = wires.pauses},
                 .board =
                     {
                      .ops = {.reset = infra::OptRef<app::IBoardReset>{board_reset_}},
                      .boot_handoff = plat.programmer.boot_handoff(),
                      .programmer = bitstream_,
                      .fabric_cell = wires_.device.fabric_cell_,
                      .aperture = plat.fpga_mem,
                      .ocram_window = plat.ocram_window,
                      .ocram_platform = plat.ocram_platform,
                      .pin_levels = wires_.device.pin_levels_,
                      .clock = ground_.clock,
                      .link_standing = plat.link_standing,
                      .link_lender = plat.link_lender,
                      .lw_reach = plat.lw_reach},
                 .storage = {.vfs = plat.vfs,
                             .window_map = window_map_,
                             .status_cell = wires_.device.status,
                             .mount_status_cell = wires_.device.mount_status,
                             .save_extent_cell = wires_.device.save_extent,
                             .remount_cell = disc_io_.parts().remount,
                             .mount_reads_cell = disc_io_.parts().mount_reads,
                             .mount_refusal_cell = disc_io_.parts().mount_refusals,
                             .file_tx_level_cell = wires_.device.file_tx_level,
                             .save_state_asks = infra::OptRef{wires_.device.save_state_asks_},
                             .save_state_facts =
                                 infra::OptRef{std::as_const(wires_.device.save_state_facts_)},
                             .save_stages =
                                 app::SaveStageDirector::Ends{
                                     .orders = disc_io_.parts().save_orders,
                                     .report = disc_io_.parts().save_cell}},
                 .services =
                     {.config_cell = wires_.device.config_cell_,
                      .ini_cell =
                          wires_.device.ini_cell_,
                      .video_ini_cell = wires_.device.video_ini_cell_,
                      .ini_problems_cell = wires_.device.ini_problems_cell_,
                      .core_mode_cell = wires_.device.core_mode_cell_,
                      .identity_record_cell = wires_.device.identity_record_cell_,
                      .conf_str_cell = wires_.device.conf_str_cell_,
                      .cheat_catalog_cell = wires_.device.cheat_catalog_,
                      .ladder_cell = wires_.device.ladder_cell_,
                      .option_cell = wires_.device.option,
                      .launcher_demand = front.launcher_demand,
                      .launcher_wake = front.launcher_wake,
                      .stdout_routing = true,
                      .osd_mask_cell =
                          infra::OptRef<const app::OsdMaskCell>{wires_.device.osd_mask_cell_},
                      .menu_focus_cell =
                          infra::OptRef<const app::MenuFocusCell>{wires_.device.menu_focus_cell_},
                      .config_value_cell =
                          infra::OptRef<const app::ConfigValueCell>{wires_.device.config_value},
                      .share_grant = infra::OptRef<app::ShareGrantCell>{wires_.device.share_grant_},
                      .nic = nic_.inbox(),
                      .log_lane = infra::OptRef<app::MainLogLane>{wires_.device.main_log_lane_},
                      .companion_binds =
                          infra::OptRef<app::pcm::CompanionHost::Binds>{pcm_.parts().host.binds()},
                      .services_view =
                          infra::OptRef<app::ServicesViewCell>{wires_.device.services_view},
                      .slot_occupancy =
                          infra::OptRef<app::SlotOccupancyCell>{wires_.device.slot_occupancy},
                      .bootcore = infra::OptRef<app::BootcoreCell>{wires_.device.bootcore_cell_},
                      .display_id =
                          infra::OptRef<const app::DisplayIdCell>{wires_.device.display_id_cell_},
                      .load_choice = infra::OptRef<app::LoadChoiceCell>{wires_.device.load_choice},
                      .uart_view = infra::OptRef<app::UartViewCell>{wires_.device.uart_view},
                      .input_rules =
                          infra::OptRef<svc::input::InputRulesCell>{wires_.device.input_rules_}},
                 .factory = {.bay = wires_.device.bay_,
                             .bay_releases = wires_.device.bay_releases_,
                             .core_terms = session_.core_terms(),
                             .sectors =
                                 app::CoreBuilder::SectorCells{.grant = wires_.device.sector_grant_,
                                                               .route = wires_.device.sector_route_,
                                                               .lease = wires_.device.sector_lease_,
                                                               .wake =
                                                                   infra::OptRef<xthread::WakeFlag>{
                                                                       ground_.wakes.io_wake}},
                             .osds = app::CoreBuilder::OsdCells{.grant = wires_.device.osd_grant_,
                                                                .lease = wires_.device.osd_lease_},
                             .sys = app::CoreBuilder::SysCells{.grant = wires_.device.sys_grant_,
                                                               .route = wires_.device.sys_route_,
                                                               .lease = wires_.device.sys_lease_,
                                                               .wake =
                                                                   infra::OptRef<xthread::WakeFlag>{
                                                                       ground_.wakes.io_wake}},
                             .pads =
                                 app::CoreBuilder::PadCells{
                                     .grant = wires_.device.pad_grant_,
                                     .lease = wires_.device.pad_lease_,
                                     .wake = infra::OptRef<xthread::WakeFlag>{ground_.wakes
                                                                                  .input_ctrl}}}}},
      frame_counter_{app::CoreFrameCounter::Wiring{
          .link = plat.link,
          .clock = ground_.clock,
          .demand = infra::OptRef<const app::FrameDemandCell>{wires_.device.frame_demand_},
          .out = infra::OptRef<app::CoreFrameCell>{wires_.device.core_frames_}}} {

    static_assert(svc::IoMain::kMaxCoworkers >= 13);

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

             .vsync = infra::opt_ref_of(frame_ ? &frame_->frame_cell() : nullptr),
             .main_doorbells = main_doorbell_set_(),
             .status = wires_.device.status,
             .option = wires_.device.option,
             .host_vitals = wires_.device.host_vitals,
             .services_view = wires_.device.services_view,
             .slot_occupancy = wires_.device.slot_occupancy,
             .bootcore = wires_.device.bootcore_cell_,
             .load_choice = wires_.device.load_choice,
             .uart_view = wires_.device.uart_view,
             .diag_counters = wires_.device.diag_counters},
        .cells =
            {.config = wires_.device.config_cell_,
             .conf_str = wires_.device.conf_str_cell_,
             .cheat_blob = wires_.device.cheat_blob_,
             .cheat_catalog = wires_.device.cheat_catalog_,
             .cheat_link = cheat_link_,
             .states_asks = wires_.device.save_state_asks_,
             .states_facts = wires_.device.save_state_facts_,
             .save_copy = wires_.device.save_copy_,
             .io_windows = disc_io_.parts().io_windows,
             .ui_windows = ui_window_map_,
             .frame_demand = wires_.device.frame_demand_,
             .core_frames = wires_.device.core_frames_,
             .ini = wires_.device.ini_cell_,
             .ini_problems = wires_.device.ini_problems_cell_,
             .disk_activity = ground_.wakes.disk_activity,
             .menu_focus = wires_.device.menu_focus_cell_,
             .info_notices = wires_.device.info_notices_},
        .session = {.link = session_, .owner = owner_},
    };
}

infra::OptRef<app::UartModeController::Handoffs> DeviceBlock::uart_handoffs() noexcept {
    return uart_handoffs_;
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

std::optional<svc::IoMain> DeviceBlock::make_io_main(const MainCx& cx) noexcept {
    return disc_io_.make_io_main(cx);
}

std::optional<svc::NicMain> DeviceBlock::make_nic_main(const MainCx& cx) noexcept {
    return nic_.make_nic_main(cx);
}

void DeviceBlock::ride_io(svc::IoMain& io, const IoRiders& riders) noexcept {
    disc_io_.ride_io(io, riders, ground_.verdict);
}

void DeviceBlock::seat_boot_cookie(const BootParts& plat) noexcept {
    if (const auto page = plat.programmer.boot_handoff()) {
        owner_.set_boot_cookie(proto::MemSizeCookie::of(page->boot_cookie()));
    }
}

svc::SaveStageOrders& DeviceBlock::save_stage_orders() noexcept {
    return disc_io_.save_orders();
}

const svc::SaveStageCell& DeviceBlock::save_stage_cell() const noexcept {
    return disc_io_.save_cell();
}

void DeviceBlock::latch_input() noexcept {
    input_.latch_cfg();
}

}
