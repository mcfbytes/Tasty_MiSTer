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

namespace mister::fw {

using namespace mister;

std::optional<app::CmdFifo> DeviceBlock::open_cmd_fifo(
    const BootParts& plat,
    app::ICmdVerbSink& route
) noexcept {
    auto f = app::CmdFifo::open(plat.cmd_fifo_path, route);
    if (!f) {
        opened_.refuse("T-UI: CmdFifo::open", f.error());
        return std::nullopt;
    }
    return std::optional<app::CmdFifo>{std::in_place, std::move(*f)};
}

std::unique_ptr<hal::IFbScanout> DeviceBlock::choose_scanout(
    const BootParts& plat,
    app::VideoPump& video,
    xthread::WakeFlag& main_wake,
    OpenVerdict& verdict
) {
    const infra::OptRef<const hal::ScanoutLimits> limits = plat.video.scanout.limits();
    if (limits && plat.scanout_ask)
        return std::make_unique<app::BlockFbScanout>(*plat.scanout_ask, *limits, main_wake);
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
        .diag = session_.diag_cell(),
        .diag_ask = infra::OptRef<xthread::Telemetry<std::uint32_t, SeatTag::Diag>>{diag_ask_},
        .ladder = infra::OptRef<const app::LadderStateCell>{ladder_cell_},
        .sess =
            {.pause_expiries = diag.pause_expiries,
             .recover_polls = diag.recover_polls,
             .save_write_failures = diag.tally.save_write_failures,
             .fallbacks = diag.fallbacks,
             .ini_write_failures = diag.tally.ini_write_failures},
        .doorbell = diag.doorbell,
        .round_timing = plat.round_timer.cell(),
        .round_traces = plat.round_timer.traces(),

        .frames = infra::opt_ref_of(frame_ != nullptr ? &frame_->frame_cell() : nullptr),
        .screenshots = capture_.parts().shots,
        .sector_route = infra::OptRef<const app::SectorRouteCell>{sector_route_},
        .osd_route = infra::OptRef<const app::OsdRouteCell>{osd_route_},
        .sys_route = infra::OptRef<const app::SysRouteCell>{sys_route_},
        .sector_lease = infra::OptRef<const app::SectorLeaseCell>{sector_lease_},
        .osd_lease = infra::OptRef<const app::OsdLeaseCell>{osd_lease_},
        .sys_lease = infra::OptRef<const app::SysLeaseCell>{sys_lease_},
        .io_pass = infra::OptRef<const svc::IoPassCell>{disc_io_.parts().io_pass},
        .pad_route = infra::OptRef<const app::PadRouteCell>{pad_route_},
        .pad_lease = infra::OptRef<const app::PadLeaseCell>{pad_lease_},
        .main_log = infra::OptRef<app::MainLogLane>{main_log_lane_},
    };
}

DiagSampler::Services DeviceBlock::diag_services() noexcept {
    const InputBlock::Parts in = input_.parts();
    const CaptureBlock::Parts cap = capture_.parts();
    return DiagSampler::Services{
        .frame_source = cap.source,
        .input_sample = in.main
            ? infra::OptRef<const app::input::InputSample>{in.pipeline->sample()}
            : infra::OptRef<const app::input::InputSample>{},
        .input_build = in.main ? infra::OptRef<app::input::InputBuild>{in.build}
                               : infra::OptRef<app::input::InputBuild>{},
        .prefetch = disc_io_.prefetch_open()
            ? infra::OptRef<const svc::disc::ChdPrefetch>{disc_io_.prefetch()}
            : infra::OptRef<const svc::disc::ChdPrefetch>{},
    };
}

void DeviceBlock::grant_pause(SeatTag seat, xthread::PauseLatch& latch) noexcept {
    owner_.grant_pause(hal::seat_of(threads_, seat), latch);
}

template <class M>
concept HasPauseLatch = requires(M& m) { m.pause_latch(); };

template <class... Rows>
consteval bool owners_park(SeatList<Rows...>, const hal::ThreadMap& m) {
    return (
        (hal::seat_of(m, Rows::seat).seat_policy.ddr != hal::DdrMapping::Owner
         || HasPauseLatch<typename Rows::Main>)
        && ...
    );
}

static_assert(
    hal::every_thread_map([](const hal::ThreadMap& m) { return owners_park(SeatMainList{}, m); }),
    "every DdrMapping::Owner seat's main serves a pause latch"
);

template <class Row>
void DeviceBlock::grant_if_latched_(const ThreadAssembly::SeatMains& mains) noexcept {
    using M = typename Row::Main;
    if constexpr (HasPauseLatch<M>) {
        if (M* m = mains.get<M>(); m != nullptr)
            grant_pause(Row::seat, m->pause_latch());
    }
}

template <class... Rows>
void DeviceBlock::grant_latched_(
    const ThreadAssembly::SeatMains& mains,
    SeatList<Rows...>
) noexcept {
    (grant_if_latched_<Rows>(mains), ...);
}

void DeviceBlock::grant_pauses(
    const ThreadAssembly::SeatMains& mains,
    infra::OptRef<UiMain> ui
) noexcept {
    if (ui)
        grant_pause(SeatTag::Ui, ui->pause_latch());
    static_assert(
        HasPauseLatch<app::input::InputMain>
            && HasPauseLatch<app::pcm::PcmMain>
            && HasPauseLatch<svc::disc::PrefetchMain>
            && HasPauseLatch<svc::IoMain>,
        "a renamed pause_latch() would silently drop that seat's grant"
    );
    grant_latched_(mains, SeatMainList{});
}

DeviceBlock::DeviceBlock(const BootParts& plat, app::IStopSignal& stop,
                         const Parts::Frontend& front)
    : threads_(plat.threads), io_doorbells_(open_io_doorbells_()),
      main_doorbells_(open_main_doorbells_()), disk_relays_{io_wake_}, hdmi_level_{pin_levels_},
      events_(), owner_events_(), clock_(), input_rx_{input_ctrl_}, switch_park_{main_wake_},
      main_rx_{main_wake_}, menu_keys_{ui_wake_}, uart_handoffs_{ui_wake_},
      link_router_{main_rx_, ui_rx_, input_rx_}, ui_writes_{plat.vfs, io_wake_},
      input_{InputWiring{
          .plat = plat,
          .diag = diag_log_,
          .edge_reset = edge_reset_,
          .hotplug = hotplug_,
          .input_ctrl = input_ctrl_,
          .main_wake = main_wake_,
          .disk_activity = disk_activity_,
          .router = link_router_,
          .input_rx = input_rx_,
          .menu_keys = menu_keys_,
          .rumble_levels = rumble_levels_,
          .pad_grant = pad_grant_,
          .pad_route = pad_route_,
          .pad_lease = pad_lease_,
          .clock = clock_,
          .verdict = opened_,
          .launcher_state = front.launcher_state,
          .launcher_keys = front.launcher_keys,
      }},
      video_pump_{plat.vfs,
                  clock_,
                  plat.video,
                  {},
                  hdmi_level_,
                  app::VideoPump::Wiring{
                      .activity = input_.parts().activity,
                      .gates = input_.parts().gates,
                      .link_tx = ui_inbox_,
                      .replies = link_router_,
                      .ini = ini_cell_,
                      .writes = infra::OptRef<app::recents::UiWriteLane>{ui_writes_},
                  }},
      fixed_output_(app::FixedOutputGeometry::of(plat.video.output)),
      scanout_(choose_scanout(plat, video_pump_, main_wake_, opened_)),
      frame_(open_frame_clock(plat.video.vsync_device, clock_, opened_)),
      pcm_{plat, clock_, main_wake_, opened_}, disc_io_{DiscIoWiring{
                                                            .plat = plat,
                                                            .clock = clock_,
                                                            .io_wake = io_wake_,
                                                            .main_wake = main_wake_,
                                                            .input_ctrl = input_ctrl_,
                                                            .io_doorbells = io_doorbell_set_(),
                                                            .disk_relays = disk_relays_,
                                                            .geometry = disc_geometry_,
                                                            .counters = disc_counters_,
                                                            .sector_grant = sector_grant_,
                                                            .sector_route = sector_route_,
                                                            .sector_lease = sector_lease_,
                                                            .sys_grant = sys_grant_,
                                                            .sys_route = sys_route_,
                                                            .sys_lease = sys_lease_,
                                                            .share_grant = share_grant_,
                                                            .status = status_snapshots_,
                                                            .info = info_notices_,
                                                            .rumble = rumble_levels_,
                                                        },
                                                        opened_},
      capture_{plat, video_pump_.geometry_cell(), opened_},
      surface_{osd_grant_, osd_route_, osd_lease_, plat.link}, cheat_link_{cheat_blob_},
      board_reset_{plat.bridges},

      parts_{app::SessionSeats{
          .video = video_pump_.wire(),
          .rumble_players = input_.parts().rumble_players,
          .osd = surface_.wire(),
          .link_inbox = main_inbox_,
          .link_rx = main_rx_,
          .fabric_cell = fabric_cell_,
          .switch_park = switch_park_,
          .config_cell = config_cell_,
          .identity_record_cell = identity_record_cell_,
          .ui_inbox = ui_inbox_,
          .input_inbox = input_.parts().inbox,
          .router = link_router_,
          .diag_ask =
              infra::OptRef<const xthread::Telemetry<std::uint32_t, SeatTag::Diag>>{diag_ask_},
          .unbound_discs = unbound_discs_.service,
          .pin_levels = pin_levels_,
          .main_wake = main_wake_,
          .exec = plat.exec,
          .core_state = core_state_,
          .clock = clock_,

          .input_emitter = input_.parts().emit.emitter(),

          .log_lane = plat.rt_lane,
          .cheats = cheat_link_,
          .bay = bay_,
          .bay_releases = bay_releases_,
          .vfs = infra::OptRef<const svc::Vfs>{plat.vfs},
          .uart_handoffs = infra::opt_ref_of(front.grants_uart ? &uart_handoffs_ : nullptr),
          .doorbells = plat.doorbells,
          .ocram_run = plat.ocram_run,
          .board_link = infra::OptRef<hal::IBoardLink>{plat.link},
          .fpga_mem = plat.fpga_mem,
          .aperture_node = plat.aperture_node,
          .lw_window = plat.lw_window,
          .doorbell_nodes = plat.doorbell_nodes,
          .doorbell_cpus = hal::cpus_off_rt(plat.threads),
          .status_snapshots =
              infra::OptRef<const proto::link::StatusSnapshotCell>{status_snapshots_},

          .storage_channel = infra::OptRef<proto::IStorageChannel>{disc_io_.parts().storage},
          .lamp = plat.disk_lamp,
          .disk_activity = infra::OptRef<xthread::WakeFlag>{disk_activity_},
          .remount = infra::OptRef<cores::RemountCell>{disc_io_.parts().remount},
          .mount_reads = infra::OptRef<cores::MountReadsCell>{disc_io_.parts().mount_reads},

          .board_ops = {.stop = infra::OptRef<app::IStopSignal>{stop}},
          .save_copy = infra::OptRef<const cores::SaveCopyCell>{save_copy_},
          .services = services_(),
          .osd_mask_cell = infra::OptRef<app::OsdMaskCell>{osd_mask_cell_},
      }
                 .parts()},
      session_{plat.link, plat.link, plat.link, plat.link_standing, events_, parts_},
      bitstream_{plat.programmer, plat.bridges, plat.vfs, plat.program_chunk},
      window_map_{plat.aperture_node}, ui_window_map_{plat.aperture_node},
      nic_{plat.regions, opened_},
      owner_{
          switch_park_,
          app::SessionOwner::Link{
              .crossings = {.inbox = main_inbox_,
                            .rx = main_rx_,
                            .owner_events = owner_events_,
                            .main_wake = main_wake_,
                            .main_doorbells = main_doorbell_set_(),
                            .io_wake = infra::OptRef<xthread::WakeFlag>{io_wake_}},
              .board =
                  {
                   .ops = {.reset = infra::OptRef<app::IBoardReset>{board_reset_}},
                   .boot_handoff = plat.programmer.boot_handoff(),
                   .programmer = bitstream_,
                   .fabric_cell = fabric_cell_,
                   .aperture = plat.fpga_mem,
                   .ocram_window = plat.ocram_window,
                   .ocram_platform = plat.ocram_platform,
                   .pin_levels = pin_levels_,
                   .clock = clock_,
                   .link_standing = plat.link_standing,
                   .link_lender = plat.link_lender,
                   .lw_reach = plat.lw_reach},
              .storage = {.vfs = plat.vfs,
                          .window_map = window_map_,
                          .status_cell = session_.status_cell(),
                          .mount_status_cell = session_.mount_status_cell(),
                          .save_extent_cell = session_.save_extent_cell(),
                          .remount_cell = disc_io_.parts().remount,
                          .mount_reads_cell = disc_io_.parts().mount_reads,
                          .mount_refusal_cell = disc_io_.parts().mount_refusals,
                          .file_tx_level_cell = session_.file_tx_level_cell(),
                          .save_state_asks = infra::OptRef{save_state_asks_},
                          .save_state_facts = infra::OptRef{std::as_const(save_state_facts_)},
                          .save_stages =
                              app::SaveStageDirector::Ends{.orders = disc_io_.parts().save_orders,
                                                           .report = disc_io_.parts().save_cell}},
              .services = {.config_cell = config_cell_,
                           .ini_cell = ini_cell_,
                           .identity_record_cell = identity_record_cell_,
                           .conf_str_cell = conf_str_cell_,
                           .cheat_catalog_cell = cheat_catalog_,
                           .ladder_cell = ladder_cell_,
                           .option_cell = session_.option_cell(),
                           .launcher_demand = front.launcher_demand,
                           .launcher_wake = front.launcher_wake,
                           .stdout_routing = true,
                           .osd_mask_cell = infra::OptRef<const app::OsdMaskCell>{osd_mask_cell_},
                           .menu_focus_cell =
                               infra::OptRef<const app::MenuFocusCell>{menu_focus_cell_},
                           .config_value_cell =
                               infra::OptRef<const app::ConfigValueCell>{
                                   session_.config_value_cell()},
                           .share_grant = infra::OptRef<app::ShareGrantCell>{share_grant_},
                           .nic = nic_.inbox(),
                           .log_lane = infra::OptRef<app::MainLogLane>{main_log_lane_},
                           .companion_binds =
                               infra::OptRef<app::pcm::CompanionHost::Binds>{
                                   pcm_.parts().host.binds()}},
              .factory = {.bay = bay_,
                          .bay_releases = bay_releases_,
                          .core_terms = session_.core_terms(),
                          .sectors =
                              app::CoreBuilder::SectorCells{
                                  .grant = sector_grant_,
                                  .route = sector_route_,
                                  .lease = sector_lease_,
                                  .wake = infra::OptRef<xthread::WakeFlag>{io_wake_}},
                          .osds =
                              app::CoreBuilder::OsdCells{.grant = osd_grant_, .lease = osd_lease_},
                          .sys =
                              app::CoreBuilder::SysCells{
                                  .grant = sys_grant_,
                                  .route = sys_route_,
                                  .lease = sys_lease_,
                                  .wake = infra::OptRef<xthread::WakeFlag>{io_wake_}},
                          .pads =
                              app::CoreBuilder::PadCells{
                                  .grant = pad_grant_,
                                  .lease = pad_lease_,
                                  .wake = infra::OptRef<xthread::WakeFlag>{input_ctrl_}}}}},
      frame_counter_{app::CoreFrameCounter::Wiring{
          .link = plat.link,
          .clock = clock_,
          .demand = infra::OptRef<const app::FrameDemandCell>{frame_demand_},
          .out = infra::OptRef<app::CoreFrameCell>{core_frames_}}} {

    static_assert(svc::IoMain::kMaxCoworkers >= 12);

    const app::RunPolicy& policy = front.policy;
    video_pump_.apply_run_policy(policy);
    owner_.apply_run_policy(policy);
    pcm_.install_servants();
}

DeviceBlock::Parts DeviceBlock::parts() noexcept {
    const InputBlock::Parts in = input_.parts();
    return Parts{
        .wires =
            {.diag = diag_log_,
             .clock = clock_,
             .main_wake = main_wake_,
             .main_stop = main_stop_,
             .ui_wake = ui_wake_,
             .io_wake = io_wake_,
             .ui_writes = ui_writes_,
             .ui_inbox = ui_inbox_,
             .video = video_pump_,
             .scanout = *scanout_,
             .output = output_geometry(),
             .key_focus = in.key_focus,
             .core_input = in.core_input,
             .joymap = in.joymap,
             .menu_keys = menu_keys_,
             .osd = surface_.wire(),
             .events = events_,
             .owner_events = owner_events_,
             .frames = frame_counter_,
             .input_emit = in.emit,

             .vsync = infra::opt_ref_of(frame_ ? &frame_->frame_cell() : nullptr),
             .main_doorbells = main_doorbell_set_()},
        .cells =
            {.config = config_cell_,
             .conf_str = conf_str_cell_,
             .cheat_blob = cheat_blob_,
             .cheat_catalog = cheat_catalog_,
             .cheat_link = cheat_link_,
             .states_asks = save_state_asks_,
             .states_facts = save_state_facts_,
             .save_copy = save_copy_,
             .io_windows = disc_io_.parts().io_windows,
             .ui_windows = ui_window_map_,
             .frame_demand = frame_demand_,
             .core_frames = core_frames_,
             .ini = ini_cell_,
             .disk_activity = disk_activity_,
             .menu_focus = menu_focus_cell_,
             .info_notices = info_notices_},
        .session = {.link = session_, .owner = owner_},
    };
}

infra::OptRef<app::UartModeController::Handoffs> DeviceBlock::uart_handoffs() noexcept {
    return parts_.uart_handoffs;
}

std::optional<os::EpollSet> DeviceBlock::open_io_doorbells_() {
    auto s = os::EpollSet::create();
    if (!s) {
        opened_.refuse("T-IO: epoll_create1(doorbells)", s.error());
        return std::nullopt;
    }
    return std::optional<os::EpollSet>{std::move(*s)};
}

std::optional<os::EpollSet> DeviceBlock::open_main_doorbells_() {
    auto s = os::EpollSet::create();
    if (!s) {
        opened_.refuse("MAIN: epoll_create1(doorbells)", s.error());
        return std::nullopt;
    }
    return std::optional<os::EpollSet>{std::move(*s)};
}

infra::OptRef<const os::EpollSet> DeviceBlock::main_doorbell_set_() noexcept {
    return main_doorbells_ ? infra::OptRef<const os::EpollSet>{*main_doorbells_}
                           : infra::OptRef<const os::EpollSet>{};
}

infra::OptRef<const os::EpollSet> DeviceBlock::io_doorbell_set_() noexcept {
    return io_doorbells_ ? infra::OptRef<const os::EpollSet>{*io_doorbells_}
                         : infra::OptRef<const os::EpollSet>{};
}

app::LinkSessionParts::Services DeviceBlock::services_() noexcept {
    const PcmBlock::Parts pcm = pcm_.parts();
    return disc_io_.services(pcm.feeder, pcm.mailbox, disk_relays_);
}

void DeviceBlock::open_wires(const BootParts& plat) noexcept {
    if (auto o = diag_log_.open(plat.diag_path); !o) {
        opened_.refuse("diag sink: DiagLog::open", o.error());
    }
    diag_log_.set_echo_stderr(true);
}

void DeviceBlock::open_seats(const BootParts& plat, const Parts::Seats& seats) noexcept {

    seats.diag.set_screenshot_dir(std::string(plat.vfs.root_path()) + "/screenshots");

    if (frame_ != nullptr) {
        frame_main_.emplace(*frame_);
        seats.mains.bind(&*frame_main_);
    }

    input_.open_seat(seats.mains);
    disc_io_.bind_disc_seats(seats.mains);
    pcm_.open_seat(seats.mains);

    disc_io_.open_io_seats(seats.mains, seats.save_states, ui_writes_, disk_relays_, opened_);

    nic_.open_seat(seats.mains, infra::OptRef{main_wake_});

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

void DeviceBlock::latch_input(
    std::span<const svc::input::DeadzoneRule> deadzones,
    bool rumble
) noexcept {
    input_.latch_cfg(deadzones, rumble);
}

}
