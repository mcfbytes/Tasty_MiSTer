// SPDX-License-Identifier: GPL-3.0-or-later
#include "menu_block.h"

#include "app/audio_pump.h"
#include "app/hd/hd_look_ini.h"
#include "app/info_notice.h"
#include "app/video_filter_desk.h"
#include "hal/axi.h"
#include "hal/board_regions.h"
#include "infra/opt_ref.h"
#include "infra/path_text.h"
#include "infra/prelude.h"
#include "infra/xthread/wake_flag.h"
#include "menu_wires.h"
#include "os/process_title.h"
#include "proto/osd_rotation.h"
#include "report.h"
#include "ui_main.h"

namespace mister::fw {

using namespace mister;

namespace {

hal::PhysRegion framebuffer_region(std::span<const hal::RegionDecl> rows) noexcept {
    const auto row = hal::BoardRegions::aperture_region(rows, hal::RegionId::VideoFb);
    return row ? row->region() : hal::PhysRegion{};
}

}

static_assert(
    UiSink::kSeat == UiMain::kSeat,
    "item: UiSink is installed into UiMain (the hub's Mains) and "
    "runs on whatever seat that main takes."
);
static_assert(
    HostFacts::kSeat == UiMain::kSeat,
    "item: the host sampler runs inside ui::UiRound::round, which "
    "is UiMain's last tick seat."
);

MenuBlock::MenuBlock(
    const BootParts& plat,
    const DeviceBlock::Parts& parts,
    OpenVerdict& verdict,
    LauncherBlock& launcher,
    MenuWires& wires,
    infra::OptRef<os::ProcessTitle> title
)
    : clock_{parts.wires.clock},
      diag_path_{plat.diag_path},
      trace_{parts.wires.events, parts.wires.owner_events},
      stores_{plat, parts.cells.cheat_blob, parts.wires.ui_writes},
      map_saves_{parts.wires.joymap},
      mgl_pump_{
          plat.vfs,
          parts.wires.clock,
          app::MglPump::Wiring{
              .link_tx = parts.wires.ui_inbox,
              .asks = parts.wires.ui_requests,
              .identity = parts.cells.link.identity,
              .conf = parts.cells.conf_str,
              .manifest = parts.wires.manifest,
              .names = stores_.names_,
              .diag = parts.wires.diag
          }
      },
      hps_fb_{parts.wires.scanout, parts.wires.output, framebuffer_region(plat.regions)},
      ui_vt_switch_{},
      fb_terminal_host_{app::FbTerminalHost::Wiring{
          .fb = hps_fb_,
          .vt = ui_vt_switch_,
          .video_stats = parts.cells.video.stats,
          .clock = parts.wires.clock,
          .recipe = app::TerminalRecipe::stock()
      }},
      browse_source_{plat.vfs},
      mt32_{app::Mt32UsbDesk::Wiring{
          .uart = parts.wires.uart_view,
          .storage = browse_source_,
          .writes = parts.wires.ui_writes,
          .link = mt32_link_,
          .clock = parts.wires.clock
      }},
      connect_{
          plat.connect,
          wires.connect,
          parts.ground.wakes.connect_wake,
          parts.ground.stops,
          parts.wires.bt_idle,
          verdict
      },
      config_latch_{},
      settings_{ui::SettingsPort::Wiring{
          .config = parts.cells.config,
          .view = parts.cells.owner.ini.settings_view,
          .asks = infra::OptRef<app::UiRequestRing>{parts.wires.ui_requests},
          .follower = infra::OptRef<ui::IConfigFollower>{config_latch_}
      }},
      controllers_{ui::ControllerPort::Wiring{
          .roster = infra::OptRef<const app::input::DeviceRosterCell>{parts.wires.device_roster},
          .ends = infra::OptRef<const app::input::JoyMapEnds>{parts.wires.joymap},
          .players_reset = infra::OptRef<xthread::WakeFlag>{parts.wires.players_reset},
          .notice = infra::OptRef<const app::input::InputNoticeCell>{parts.wires.input_notice}
      }},

      ui_model_{ui::MenuModel::Wiring{
          .cells =
              {.conf_str = parts.cells.conf_str,
               .status = parts.wires.status,
               .dip_labels = parts.cells.link.dip_labels,
               .dip_choices = parts.cells.link.dip_choices,
               .option = parts.wires.option,
               .config_slot = parts.cells.owner.config_slot,
               .tx_digest = parts.cells.cheat_link.tx_digest_cell(),
               .cheat_catalog = parts.cells.cheat_catalog,
               .cheats = stores_.cheats_,
               .identity = parts.cells.link.identity,
               .game_id = parts.cells.owner.game_id},
          .launcher = wires.launcher.launcher_state_,
      }},
      core_{ui::CorePort::Wiring{
          .occupancy = infra::OptRef<const app::SlotOccupancyCell>{parts.wires.slot_occupancy},
          .choice = infra::OptRef<const app::LoadChoiceCell>{parts.wires.load_choice},
          .uart = infra::OptRef<const app::UartViewCell>{parts.wires.uart_view},
          .save_states = infra::OptRef<const app::SaveStateFactsCell>{parts.cells.states_facts},
          .config_value = infra::OptRef<const app::ConfigValueCell>{parts.wires.config_value}
      }},

      ui_context_{
          .played = stores_.played_,
          .cheats = stores_.cheats_,
          .connect = connect_.port(),
          .core = core_,
          .files = plat.vfs,
          .identity = parts.cells.link.identity,
          .menu_lock = ui_model_.lock(),
          .bootcore = parts.wires.bootcore,
          .video_geometry = parts.cells.video.geometry,
          .doc_reads = parts.wires.doc_reads,
          .script_output = parts.cells.owner.script_output,
          .disk_activity = parts.cells.disk_activity,
          .ini = parts.cells.ini,
          .recents = infra::OptRef<app::recents::RecentsStore>{stores_.recents_},
          .names = infra::OptRef<app::NameConfig>{stores_.names_},
          .ui_requests = infra::OptRef<app::UiRequestRing>{parts.wires.ui_requests},
          .settings = infra::OptRef<ui::SettingsPort>{settings_},
          .writes = infra::OptRef<app::recents::UiWriteLane>{parts.wires.ui_writes},
          .terminal = infra::OptRef<app::FbTerminalHost>{fb_terminal_host_},
          .filters = infra::OptRef<app::VideoFilterDesk>{parts.wires.video.filters()},
          .audio = infra::OptRef<app::AudioPump>{parts.wires.video.audio()},
          .video = infra::OptRef<app::VideoPump>{parts.wires.video},
          .picture = infra::OptRef<app::PicturePlaceDesk>{parts.wires.video.picture_place()},
          .mt32 = infra::OptRef<app::Mt32UsbDesk>{mt32_}
      },
      api_desk_{ApiDesk::Wiring{
          .channel = wires.api.channel_,
          .notices = wires.api.notices_,
          .api_wake = parts.ground.wakes.api_wake,
          .session = wires.api.session_,
          .identity = parts.cells.link.identity,
          .conf_str = parts.cells.conf_str,
          .asks = parts.wires.ui_requests,
          .mgl = mgl_pump_,
          .audio = parts.wires.video.audio(),
          .menu = ui_model_,
          .ctx = ui_context_,
          .clock = parts.wires.clock
      }},
      cd_notices_{app::CdSaveNotices::Wiring{
          .tally = parts.cells.cd_tally,
          .menu_focus = infra::OptRef<const app::MenuFocusCell>{parts.cells.menu_focus},
          .info = info_sink_
      }},
      ui_sink_{UiSink::Wiring{
          .menu = ui_model_,
          .ctx = ui_context_,
          .trace = trace_,
          .mgl = mgl_pump_,
          .video = parts.wires.video,
          .input = parts.wires.core_input,
          .identity = parts.cells.link.identity,
          .conf_str = parts.cells.conf_str,
          .title = title,
          .api = infra::OptRef<ApiDesk>{api_desk_}
      }},
      hd_{plat,
          parts.wires.clock,
          hps_fb_,
          parts.wires.output,
          parts.cells.video.stats,
          wires.hd,
          parts.ground.wakes.hd_wake,
          parts.ground.stops,
          verdict},
      hd_fatal_{wires.hd_fatal},

      status_{ui::StatusPort::Wiring{
          .vitals = parts.wires.host_vitals.viewer(),
          .services = infra::OptRef<const app::ServicesViewCell>{parts.wires.services_view},
          .link_counters = infra::OptRef<const app::DiagCountersCell>{parts.wires.diag_counters},
          .video = infra::OptRef<const app::VideoStatsCell>{parts.cells.video.stats},
          .osd_status = infra::OptRef<const app::hd::HdOsdStatusCell>{hd_.status()},
          .ini_problems = infra::OptRef<const app::IniProblemsCell>{parts.cells.ini_problems}
      }},

      host_facts_{read_boot_facts(plat), connect_.port(), status_, ui_model_},
      ui_round_{
          parts.wires.osd,
          ui::UiRound::InputEnds{
              .key_focus = parts.wires.key_focus,
              .binding = parts.wires.core_input,
              .joymap = infra::OptRef<const app::input::JoyMapEnds>{parts.wires.joymap}
          },
          parts.wires.clock,
          ui_model_,
          ui_context_,
          ui::UiRound::Wiring{
              .browse = browse_source_,
              .link_tx = parts.wires.ui_inbox,
              .sampler = host_facts_,
              .osd_file = ui_sink_,
              .conf_str = parts.cells.conf_str,
              .idle = parts.cells.owner.ini.idle,
              .ini = parts.cells.ini,
              .hd = hd_.screen(),
              .writes = infra::OptRef<app::recents::UiWriteLane>{parts.wires.ui_writes},
              .video = infra::OptRef<const app::VideoPump>{parts.wires.video},
              .fb = infra::OptRef<const app::HpsFramebuffer>{hps_fb_},
              .output = infra::OptRef<const app::IOutputGeometry>{parts.wires.output},
              .autosave = infra::opt_ref_of(&parts.cells.owner.ini.autosave),
              .save_director = infra::opt_ref_of(&parts.cells.owner.save_director),
              .menu_focus = infra::OptRef<app::MenuFocusCell>{parts.cells.menu_focus},
              .info_notices = infra::opt_ref_of(&parts.cells.info_notices),
              .core_notice = infra::opt_ref_of(&parts.cells.owner.core_notice),
              .disk_notices = parts.cells.disk_notices,
              .cart_notices = infra::opt_ref_of(&parts.cells.cart_notices),
              .tape = infra::opt_ref_of(&parts.cells.tape),
              .fatal = infra::OptRef<app::hd::HdFatalCell>{wires.hd_fatal},
              .main_stop = infra::OptRef<xthread::WakeFlag>{parts.wires.main_stop},
          }
      },
      save_states_{app::SaveStateAttach::Wiring{
          .asks = parts.cells.states_asks,
          .facts = parts.cells.states_facts,
          .copy = parts.cells.save_copy,
          .vfs = plat.vfs,
          .map = parts.cells.io_windows,
          .ui_map = parts.cells.ui_windows,
          .aperture = plat.fpga_mem,
          .clock = parts.wires.clock,
          .io_wake = parts.wires.io_wake,
          .toast = infra::OptRef<app::IEventSink>{ui_sink_}
      }},
      launcher_screen_{app::launcher::LauncherScreen::Wiring{
          .state = wires.launcher.launcher_state_,
          .fb_ack = wires.launcher.launcher_fb_ack_,
          .launcher_wake = launcher.wake(),
          .fb = hps_fb_,
          .video_stats = parts.cells.video.stats,
          .osd = ui_model_
      }},
      api_{ApiBlock::Wiring{
          .paths = plat.api,
          .wires = wires.api,
          .api_wake = parts.ground.wakes.api_wake,
          .stops = parts.ground.stops,
          .vfs = plat.vfs,
          .slots = parts.wires.slot_occupancy,
          .menu = ui_round_.page_cell(),
          .timing = plat.round_timer.cell(),
          .stats = plat.stats,
          .clock = parts.wires.clock,
          .verdict = verdict
      }} {

    mgl_pump_.set_info(infra::OptRef<app::InfoSink>{info_sink_});
    ui_context_.info = infra::OptRef<app::InfoSink>{info_sink_};
    ui_context_.status_port = infra::OptRef<ui::StatusPort>{status_};
    ui_context_.controllers = infra::OptRef<ui::ControllerPort>{controllers_};

    config_latch_.bind(
        UiConfigLatch::Targets{
            .ctx = ui_context_,
            .sink = ui_sink_,
            .model = ui_model_,
            .recents = stores_.recents_,
            .renderer = infra::OptRef<ui::OsdRenderer>{ui_round_.renderer()},
            .fb = infra::OptRef<app::HpsFramebuffer>{hps_fb_},
            .hd = hd_.screen()
        }
    );
}

SessionMode::Face::Parts MenuBlock::parts() noexcept {
    return Parts{
        .osd_close = ui_model_,
        .ui_sink = ui_sink_,
        .shot_sink = infra::OptRef<app::IEventSink>{ui_sink_},
        .mgl = infra::OptRef<app::MglPump>{mgl_pump_},
        .fb = infra::OptRef<app::HpsFramebuffer>{hps_fb_},
        .launcher_screen = infra::OptRef{launcher_screen_},
        .terminal = infra::OptRef<xthread::ICoworker>{fb_terminal_host_},
        .api_desk = infra::OptRef<xthread::ICoworker>{api_desk_},
        .mt32 = infra::OptRef<xthread::ICoworker>{mt32_},
        .cd_notices = infra::OptRef<xthread::ICoworker>{cd_notices_},
        .ui_round = infra::OptRef<app::IUiRoundPort>{ui_round_},
        .save_states = infra::OptRef<app::SaveStateAttach>{save_states_},
        .verdicts =
            app::recents::VerdictSinks{
                .played = infra::OptRef<app::recents::IWriteVerdict>{stores_.played_},
                .recents = infra::OptRef<app::recents::IWriteVerdict>{stores_.recents_},
                .maps = infra::OptRef<app::recents::IWriteVerdict>{map_saves_}
            },
        .ui_pages = infra::OptRef{ui_round_.page_cell()},
        .hd = infra::OptRef<const app::hd::HdOsdStatusCell>{hd_.status()},
        .hd_fatal = infra::OptRef<const app::hd::HdFatalCell>{hd_fatal_},
    };
}

void MenuBlock::on_open() noexcept {
    const Ex<void> opened = trace_.open(diag_path_);
    if (opened)
        return;
    infra::PathText what;
    (void)what.assign("event trace sink ");
    (void)what.append(diag_path_);
    (void)what.append(" (optional; the session continues)");
    report(what.c_str(), opened.error());
}

void MenuBlock::on_route_pages(app::ICmdVerbSink& route) noexcept {
    ui_context_.route = infra::OptRef<app::ICmdVerbSink>{route};
}

void MenuBlock::on_latch(const svc::ConfigSnapshot& c) noexcept {
    ui_context_.bt_reset_before_pair = c.bt_reset_before_pair();
    ui_context_.osd_rotate = c.osd_rotate();
    ui_context_.menu = ui::menu_knobs_of(c);
    {

        const mister::SeatScope seeds_as_ui{mister::SeatTag::Ui};
        ui_model_.set_menu_knobs(ui_context_.menu);
    }
    config_latch_.latch_font(c.font());
    hps_fb_.set_shrink(app::FbShrink::of_ini(c.fb_size_ini()));
    hps_fb_.set_crt_console(app::CrtConsole::of(c));
    ui_sink_.set_log_file_entry(c.log_file_entry());
    ui_sink_.set_screenshot_info(c.screenshot_info());
    stores_.latch(c);

    ui_model_.set_osd_style(c.hd_style());
    ui_model_.set_hd_look(app::hd::hd_look_from_ini(c));
    hd_.latch(c);
    connect_.latch(clock_);
    if (c.api())
        api_.open();
    api_desk_.set_enabled(api_.is_open());

    config_latch_.seed(c);
}

std::optional<app::hd::HdOsdMain> MenuBlock::on_make_hd_main(const MainCx& cx) noexcept {
    return hd_.make_main(cx);
}

std::optional<app::connect::ConnectMain> MenuBlock::on_make_connect_main(
    const MainCx& cx
) noexcept {
    return connect_.make_main(cx);
}

std::optional<app::api::ApiMain> MenuBlock::on_make_api_main(const MainCx& cx) noexcept {
    return api_.make_main(cx);
}

void MenuBlock::on_lend_to_api(
    app::ScreenshotPump& shots,
    const app::ReplayStatusCell& replay
) noexcept {
    api_desk_.lend(shots, replay);
}

}
