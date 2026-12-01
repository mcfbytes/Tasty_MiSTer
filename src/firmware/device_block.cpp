// SPDX-License-Identifier: GPL-3.0-or-later
#include "device_block.h"

#include <cerrno>
#include <cstdio>
#include <string>
#include <string_view>
#include <utility>

#include "app/flat_save_servant.h"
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

template <class Lane>
bool DeviceBlock::rides_io_(Lane& lane, const char* what) noexcept {
    const Ex<void> added = seated(io_main_, "T-IO bound past a refused open")
                               .add_coworker(lane, svc::lane_class_of<Lane>);
    if (added)
        return true;
    opened_.refuse(what, added.error());
    return false;
}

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

std::optional<app::capture::ScalerFrameSource> DeviceBlock::open_frame_source_(
    const BootParts& plat
) noexcept {
    const auto region = hal::BoardRegions::aperture_region(plat.regions, hal::RegionId::ScalerOut);
    if (!region)
        return std::nullopt;
    auto w = hal::FpgaMemory::map(*region, os::MmioRegion::Access::ReadOnly);
    if (!w) {
        opened_.refuse("screenshot: FpgaMemory::map(scaler-out)", w.error());
        return std::nullopt;
    }
    return std::optional<app::capture::ScalerFrameSource>{
        std::in_place,
        std::move(*w),
        video_pump_.geometry_cell()
    };
}

std::optional<app::input::HostLedWatch> DeviceBlock::open_led_watch_(
    const BootParts& plat
) noexcept {
    const std::string_view node = plat.kernel.activity_led;
    if (node.empty())
        return std::nullopt;
    auto watch = app::input::HostLedWatch::open(node, disk_activity_);
    if (!watch) {
        opened_.refuse("T-INPUT: HostLedWatch::open", watch.error());
        return std::nullopt;
    }
    return std::optional<app::input::HostLedWatch>{std::in_place, std::move(*watch)};
}

std::optional<app::input::InputPipeline> DeviceBlock::open_input_pipeline_(
    const Parts::Frontend& front
) noexcept {
    const std::optional<app::input::HostLedWatch>& watch = led_watch_;
    const auto led = watch ? infra::OptRef<const app::input::HostLedWatch>{*watch}
                           : infra::OptRef<const app::input::HostLedWatch>{};
    auto fds = app::input::InputDecode::Fds::create(input_ctrl_, led);
    if (!fds) {
        opened_.refuse("T-INPUT: InputDecode::Fds::create", fds.error());
        return std::nullopt;
    }
    auto service = svc::input::InputService::open(input_build_.enumerator().input_dir());
    if (!service) {
        opened_.refuse("T-INPUT: HotplugWatch::open", service.error());
        return std::nullopt;
    }
    return std::optional<app::input::InputPipeline>{
        std::in_place,
        std::move(*fds),
        input_build_,
        input_emit_,
        std::move(*service),
        clock_,
        app::input::InputDecode::Wiring{
            .diag = diag_log_,
            .inbox = input_inbox_,
            .rt_kick = rt_input_kick_,
            .cell = front.launcher_state,
            .keys = front.launcher_keys,
            .menu_keys = menu_keys_,
            .ctrl = input_ctrl_,
            .gates = gates_cell_,
            .key_focus = key_focus_,
            .hotplug = hotplug_,
            .joy_edge_reset = edge_reset_,
            .activity = activity_,
            .capture_arm = capture_arm_,
            .capture_hit = capture_hit_,
            .rumble_players = rumble_players_,
            .pads = infra::OptRef<app::input::LwPadEndpoint>{lw_pad_},
            .core_facts = core_facts_,
            .rumble_levels = infra::OptRef<const app::RumbleLevelsCell>{rumble_levels_},
        }
    };
}

std::optional<app::input::InputMain> DeviceBlock::open_input_main_() noexcept {
    if (!input_pipeline_)
        return std::nullopt;
    auto park = xthread::ParkFds::create(input_wake_);
    if (!park) {
        opened_.refuse("T-INPUT: ParkFds::create", park.error());
        return std::nullopt;
    }
    if (auto w = input_pipeline_->decode().watch(*park); !w) {
        opened_.refuse("T-INPUT: InputDecode::watch", w.error());
        return std::nullopt;
    }
    return std::optional<app::input::InputMain>{
        std::in_place,
        input_pipeline_->decode(),
        input_rx_,
        std::move(*park),
        infra::OptRef{main_wake_}
    };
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
    return DiagSampler::DeviceCells{
        .mgl_row0 = owner_.mgl_row0_cell(),
        .window_counts = owner_.window_cell(),
        .bay_counts = owner_.core_builder().counts_cell(),
        .diag = session_.diag_cell(),
        .diag_ask = infra::OptRef<xthread::Telemetry<std::uint32_t, SeatTag::Diag>>{diag_ask_},
        .ladder = infra::OptRef<const app::LadderStateCell>{ladder_cell_},
        .sess =
            {.pause_expiries = owner_.pause_expiries_cell(),
             .recover_polls = owner_.recover_polls_cell(),
             .save_write_failures = owner_.save_write_failures_cell(),
             .fallbacks = owner_.fallback_cell(),
             .ini_write_failures = owner_.ini_write_failures_cell()},
        .doorbell = owner_.doorbell_cell(),
        .round_timing = plat.round_timer.cell(),
        .round_traces = plat.round_timer.traces(),

        .frames = infra::opt_ref_of(frame_ != nullptr ? &frame_->frame_cell() : nullptr),
        .screenshots = shots_,
        .sector_route = infra::OptRef<const app::SectorRouteCell>{sector_route_},
        .osd_route = infra::OptRef<const app::OsdRouteCell>{osd_route_},
        .sys_route = infra::OptRef<const app::SysRouteCell>{sys_route_},
        .sector_lease = infra::OptRef<const app::SectorLeaseCell>{sector_lease_},
        .osd_lease = infra::OptRef<const app::OsdLeaseCell>{osd_lease_},
        .sys_lease = infra::OptRef<const app::SysLeaseCell>{sys_lease_},
        .io_pass = infra::OptRef<const svc::IoPassCell>{io_pass_},
        .pad_route = infra::OptRef<const app::PadRouteCell>{pad_route_},
        .pad_lease = infra::OptRef<const app::PadLeaseCell>{pad_lease_},
        .main_log = infra::OptRef<app::MainLogLane>{main_log_lane_},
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
        (hal::seat_of(m, Rows::seat).ddr != hal::DdrMapping::Owner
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

DeviceBlock::DeviceBlock(
    const BootParts& plat,
    app::IStopSignal& stop,
    const Parts::Frontend& front
)
    : threads_(plat.threads),
      io_doorbells_(open_io_doorbells_()),
      main_doorbells_(open_main_doorbells_()),
      events_(),
      owner_events_(),
      clock_(),
      input_rx_{input_ctrl_},
      main_rx_{main_wake_},
      link_router_{main_rx_, ui_rx_, input_rx_},
      ui_writes_{plat.vfs, io_wake_},
      video_pump_{
          plat.vfs,
          clock_,
          plat.video,
          {},
          hdmi_level_,
          app::VideoPump::Wiring{
              .activity = activity_,
              .gates = gates_cell_,
              .link_tx = ui_inbox_,
              .replies = link_router_,
              .ini = ini_cell_,
              .writes = infra::OptRef<app::recents::UiWriteLane>{ui_writes_},
          }
      },
      input_emit_{
          edge_reset_,
          plat.link,
          link_router_,
          app::input::PadRelayEnds{
              .input_rx = infra::OptRef<app::LinkRxChannel<SeatTag::Input>>{input_rx_},
              .route = infra::OptRef<const app::PadRouteCell>{pad_route_}
          }
      },
      lw_pad_(
          app::input::LwPadEndpoint::Wiring{
              .grant = pad_grant_,
              .route = pad_route_,
              .lease = pad_lease_,
              .relay = input_emit_.relay_cell()
          }
      ),
      input_build_{
          plat.vfs,
          app::input::InputBuild::Ends{core_facts_, hotplug_, input_ctrl_.kicker()},
          plat.input_dir
      },
      rt_input_kick_(plat.exec.kicker()),
      led_watch_(open_led_watch_(plat)),
      input_pipeline_(open_input_pipeline_(front)),
      input_main_(open_input_main_()),
      frame_(open_frame_clock(plat.video.vsync_device, clock_, opened_)),
      prefetch_(),
      prefetch_main_(open_prefetch_main_()),
      pcm_feeder_{clock_, pcm_commands_, pcm_wake_, infra::OptRef<const svc::Vfs>{plat.vfs}},
      mailbox_relay_{pcm_wake_},
      companion_host_{pcm_wake_},
      pcm_main_(open_pcm_main_()),
      io_main_(open_io_main_()),
      save_stage_orders_{io_wake_},
      save_stage_keeper_{plat.vfs, clock_, save_stage_orders_, save_stage_cell_},
      save_backends_{
          svc::make_save_slot_backends(plat.vfs, save_stage_keeper_, mount_refusal_cell_)
      },
      save_relay_{plat.link, io_wake_, std::make_unique<app::FlatSaveServant>(save_stage_keeper_)},
      storage_(io_wake_),
      disc_store_{plat.vfs, disc_geometry_, disc_counters_, prefetch_},
      discs_(
          io_wake_,
          {.geometry = disc_geometry_,
           .counters = disc_counters_,
           .reader = infra::OptRef<svc::disc::IDiscReader>{disc_store_},
           .mounter = infra::OptRef<svc::disc::IDiscMounter>{disc_store_}}
      ),
      lw_sector_(
          app::LwSectorEndpoint::Wiring{
              .grant = sector_grant_,
              .route = sector_route_,
              .lease = sector_lease_,
              .geometry = disc_geometry_,
              .discs = discs_,
              .doorbells = io_doorbell_set_(),
              .saves = infra::OptRef<const svc::ISaveFilesOnIo>{storage_}
          }
      ),
      ocram_events_(
          app::OcramEventRelay::Wiring{
              .status = status_snapshots_,
              .info = info_notices_,
              .rumble = rumble_levels_,
              .input_wake = input_ctrl_.kicker()
          }
      ),
      ocram_sector_(
          app::OcramSectorEndpoint::Wiring{
              .grant = sector_grant_,
              .route = sector_route_,
              .lease = sector_lease_,
              .geometry = disc_geometry_,
              .discs = discs_,
              .doorbells = io_doorbell_set_(),
              .saves = infra::OptRef<const svc::ISaveFilesOnIo>{storage_},
              .events = infra::OptRef<app::OcramEventRelay>{ocram_events_}
          }
      ),
      lw_sys_(
          app::LwSysEndpoint::Wiring{
              .grant = sys_grant_,
              .route = sys_route_,
              .lease = sys_lease_,
              .snapshots = status_snapshots_,
              .doorbells = io_doorbell_set_()
          }
      ),
      window_jobs_(plat.vfs, io_window_map_, plat.fpga_mem, io_wake_),
      share_lane_(
          app::ShareLane::Wiring{
              .grant = share_grant_,
              .vfs = plat.vfs,
              .map = io_window_map_,
              .aperture = plat.fpga_mem
          }
      ),
      shots_(),
      frame_src_(open_frame_source_(plat)),
      surface_(),
      osd_wire_{surface_, plat.link},
      lw_osd_(
          app::LwOsdEndpoint::Wiring{
              .grant = osd_grant_,
              .route = osd_route_,
              .lease = osd_lease_,
              .surface = surface_
          }
      ),
      ocram_osd_(
          app::OcramOsdEndpoint::Wiring{
              .grant = osd_grant_,
              .route = osd_route_,
              .lease = osd_lease_,
              .surface = surface_
          }
      ),
      board_reset_{plat.bridges},
      parts_{
          .video = video_pump_.wire(),
          .rumble_players = rumble_players_,
          .osd = osd_wire_,
          .link_inbox = main_inbox_,
          .link_rx = main_rx_,
          .fabric_cell = fabric_cell_,
          .switch_park = switch_park_,
          .config_cell = config_cell_,
          .identity_record_cell = identity_record_cell_,
          .ui_inbox = ui_inbox_,
          .input_inbox = input_inbox_,
          .router = link_router_,
          .diag_ask = infra::OptRef<
              const xthread::Telemetry<std::uint32_t, SeatTag::Diag>>{diag_ask_},
          .unbound_discs = unbound_discs_.service,
          .pin_levels = pin_levels_,
          .main_wake = main_wake_,
          .exec = plat.exec,
          .core_state = core_state_,
          .clock = clock_,

          .input_emitter = input_emit_.emitter(),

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
          .lw_window = plat.lw_window,
          .doorbell_nodes = plat.doorbell_nodes,
          .doorbell_cpus = hal::cpus_off_rt(plat.threads),
          .status_snapshots = infra::OptRef<
              const proto::link::StatusSnapshotCell>{status_snapshots_},

          .storage_channel = infra::OptRef<proto::IStorageChannel>{storage_},
          .lamp = plat.disk_lamp,
          .disk_activity = infra::OptRef<xthread::WakeFlag>{disk_activity_},
          .remount = infra::OptRef<cores::RemountCell>{remount_cell_},
          .mount_reads = infra::OptRef<cores::MountReadsCell>{mount_reads_cell_},

          .board_ops = {.stop = infra::OptRef<app::IStopSignal>{stop}},
          .save_copy = infra::OptRef<const cores::SaveCopyCell>{save_copy_},
          .services = services_(),
          .osd_mask_cell = infra::OptRef<app::OsdMaskCell>{osd_mask_cell_},
      },
      session_{plat.link, plat.link, plat.link, plat.link_standing, events_, parts_},
      bitstream_{plat.programmer, plat.bridges, plat.vfs, plat.program_chunk},
      nic_{plat.regions, opened_},
      owner_{
          switch_park_,
          app::SessionOwner::Link{
              .inbox = main_inbox_,
              .rx = main_rx_,
              .config_cell = config_cell_,
              .ini_cell = ini_cell_,
              .identity_record_cell = identity_record_cell_,
              .owner_events = owner_events_,
              .conf_str_cell = conf_str_cell_,
              .cheat_catalog_cell = cheat_catalog_,
              .ladder_cell = ladder_cell_,
              .main_wake = main_wake_,

              .ops = {.reset = infra::OptRef<app::IBoardReset>{board_reset_}},
              .boot_handoff = plat.programmer.boot_handoff(),
              .stdout_routing = true,
              .launcher_demand = front.launcher_demand,
              .launcher_wake = front.launcher_wake,
              .programmer = bitstream_,
              .ocram_window = plat.ocram_window,
              .ocram_platform = plat.ocram_platform,
              .main_doorbells = main_doorbell_set_(),
              .storage = plat.vfs,
              .window_map = window_map_,
              .fabric_cell = fabric_cell_,
              .status_cell = session_.status_cell(),
              .mount_status_cell = session_.mount_status_cell(),
              .save_extent_cell = session_.save_extent_cell(),
              .remount_cell = remount_cell_,
              .mount_reads_cell = mount_reads_cell_,
              .mount_refusal_cell = mount_refusal_cell_,
              .file_tx_level_cell = session_.file_tx_level_cell(),
              .option_cell = session_.option_cell(),
              .pin_levels = pin_levels_,
              .clock = clock_,
              .save_state_asks = infra::OptRef{save_state_asks_},
              .save_state_facts = infra::OptRef{std::as_const(save_state_facts_)},
              .bay = bay_,
              .bay_releases = bay_releases_,
              .core_terms = session_.core_terms(),
              .companion_binds = infra::OptRef<app::pcm::CompanionHost::Binds>{companion_host_
                                                                                   .binds()},
              .sectors =
                  app::CoreBuilder::SectorCells{
                      .grant = sector_grant_,
                      .route = sector_route_,
                      .lease = sector_lease_,
                      .wake = infra::OptRef<xthread::WakeFlag>{io_wake_}
                  },
              .osds = app::CoreBuilder::OsdCells{.grant = osd_grant_, .lease = osd_lease_},
              .sys =
                  app::CoreBuilder::SysCells{
                      .grant = sys_grant_,
                      .route = sys_route_,
                      .lease = sys_lease_,
                      .wake = infra::OptRef<xthread::WakeFlag>{io_wake_}
                  },
              .pads =
                  app::CoreBuilder::PadCells{
                      .grant = pad_grant_,
                      .lease = pad_lease_,
                      .wake = infra::OptRef<xthread::WakeFlag>{input_ctrl_}
                  },
              .io_wake = infra::OptRef<xthread::WakeFlag>{io_wake_},
              .share_grant = infra::OptRef<app::ShareGrantCell>{share_grant_},
              .save_stages = app::SaveStageDirector::
                  Ends{.orders = save_stage_orders_, .report = save_stage_cell_},
              .log_lane = infra::OptRef<app::MainLogLane>{main_log_lane_},
              .aperture = plat.fpga_mem,
              .osd_mask_cell = infra::OptRef<const app::OsdMaskCell>{osd_mask_cell_},
              .menu_focus_cell = infra::OptRef<const app::MenuFocusCell>{menu_focus_cell_},
              .config_value_cell = infra::OptRef<
                  const app::ConfigValueCell>{session_.config_value_cell()},
              .nic = nic_.inbox(),
              .link_standing = plat.link_standing,
              .link_lender = plat.link_lender,
              .lw_reach = plat.lw_reach
          }
      },
      frame_counter_{app::CoreFrameCounter::Wiring{
          .link = plat.link,
          .clock = clock_,
          .demand = infra::OptRef<const app::FrameDemandCell>{frame_demand_},
          .out = infra::OptRef<app::CoreFrameCell>{core_frames_}
      }},
      vfs_(plat.vfs) {

    static_assert(svc::IoMain::kMaxCoworkers >= 12);

    const app::RunPolicy& policy = front.policy;
    video_pump_.apply_run_policy(policy);
    owner_.apply_run_policy(policy);
    companion_host_.install(cores::make_servants(vfs_, clock_));
}

DeviceBlock::Parts DeviceBlock::parts() noexcept {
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
             .key_focus = key_focus_,
             .core_input = core_input_,
             .joymap = joymap_,
             .menu_keys = menu_keys_,
             .osd = osd_wire_,
             .events = events_,
             .owner_events = owner_events_,
             .frames = frame_counter_,
             .input_emit = input_emit_,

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
             .io_windows = io_window_map_,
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

std::optional<svc::disc::PrefetchMain> DeviceBlock::open_prefetch_main_() {
    if (auto po = prefetch_.open(); !po) {
        opened_.refuse("T-PREFETCH: ChdPrefetch::open", po.error());
    } else if (auto fds = xthread::ParkFds::create(prefetch_.wake()); !fds) {
        opened_.refuse("T-PREFETCH: ParkFds::create", fds.error());
    } else {
        return std::optional<svc::disc::PrefetchMain>{
            std::in_place,
            prefetch_,
            std::move(*fds),
            infra::OptRef{main_wake_}
        };
    }
    return std::nullopt;
}

std::optional<app::pcm::PcmMain> DeviceBlock::open_pcm_main_() {
    if (auto fds = xthread::ParkFds::create(pcm_wake_); !fds) {
        opened_.refuse("T-PCM: ParkFds::create", fds.error());
        return std::nullopt;
    } else {
        return std::optional<app::pcm::PcmMain>{
            std::in_place,
            pcm_feeder_,
            std::move(*fds),
            pcm_commands_,
            app::pcm::PcmMain::Mailbox{mailbox_relay_, companion_host_},
            infra::OptRef{main_wake_}
        };
    }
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

std::optional<svc::IoMain> DeviceBlock::open_io_main_() {
    if (auto fds = xthread::ParkFds::create(io_wake_); !fds) {
        opened_.refuse("T-IO: ParkFds::create", fds.error());
        return std::nullopt;
    } else {
        if (!io_doorbells_)
            return std::nullopt;
        return std::optional<svc::IoMain>{
            std::in_place,
            std::move(*fds),
            infra::OptRef{main_wake_},
            *io_doorbells_,
            infra::OptRef{io_pass_}
        };
    }
}

app::LinkSessionParts::Services DeviceBlock::services_() noexcept {
    return app::LinkSessionParts::Services{
        .feeder = pcm_feeder_,
        .prefetch = prefetch_,
        .mailbox = mailbox_relay_,
        .disks = disk_relays_,
        .saves = save_relay_,
        .discs = discs_,
        .window_jobs = window_jobs_,
        .save_backends = save_backends_,
        .storage_life = infra::OptRef<svc::IStorageLifecycle>{storage_},
        .disc_backend = infra::OptRef<svc::IStorageBackend>{disc_store_},
    };
}

DiagSampler::Services DeviceBlock::diag_services() noexcept {
    return DiagSampler::Services{
        .frame_source = frame_src_ ? infra::OptRef<app::capture::IFrameSource>{*frame_src_}
                                   : infra::OptRef<app::capture::IFrameSource>{},
        .input_sample = input_main_
            ? infra::OptRef<const app::input::InputSample>{input_pipeline_->sample()}
            : infra::OptRef<const app::input::InputSample>{},
        .input_build = input_main_ ? infra::OptRef<app::input::InputBuild>{input_build_}
                                   : infra::OptRef<app::input::InputBuild>{},
        .prefetch = prefetch_main_ ? infra::OptRef<const svc::disc::ChdPrefetch>{prefetch_}
                                   : infra::OptRef<const svc::disc::ChdPrefetch>{},
    };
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

    seats.mains.bind(&seated(input_main_, "T-INPUT bound past a refused open"));
    seats.mains.bind(&seated(prefetch_main_, "T-PREFETCH bound past a refused open"));
    seats.mains.bind(&seated(pcm_main_, "T-PCM bound past a refused open"));

    (void)rides_io_(discs_, "T-IO: add_coworker(discs)");

    (void)rides_io_(lw_sector_, "T-IO: add_coworker(lw_sector)");

    (void)rides_io_(ocram_sector_, "T-IO: add_coworker(ocram_sector)");

    (void)rides_io_(lw_sys_, "T-IO: add_coworker(lw_sys)");

    (void)rides_io_(window_jobs_, "T-IO: add_coworker(window_jobs)");

    (void)rides_io_(disk_relays_, "T-IO: add_coworker(disk_relays)");

    (void)rides_io_(save_relay_, "T-IO: add_coworker(save_relay)");

    if (seats.save_states && rides_io_(*seats.save_states, "T-IO: add_coworker(save_states)")) {
        const mister::SeatScope publishes_as_ui{mister::SeatTag::Ui};
        seats.save_states->start();
    }

    (void)rides_io_(ui_writes_, "T-IO: add_coworker(ui_writes)");

    (void)rides_io_(save_stage_keeper_, "T-IO: add_coworker(save_stage_keeper)");

    (void)rides_io_(share_lane_, "T-IO: add_coworker(share_lane)");

    (void)rides_io_(storage_, "T-IO: add_coworker(storage)");

    seats.mains.bind(&seated(io_main_, "T-IO bound past a refused open"));

    nic_.open_seat(seats.mains, infra::OptRef{main_wake_});

    if (const auto page = plat.programmer.boot_handoff()) {
        owner_.set_boot_cookie(proto::MemSizeCookie::of(page->boot_cookie()));
    }
}

}
