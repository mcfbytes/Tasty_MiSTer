// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <sys/epoll.h>

#include <array>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <type_traits>

#include "app/autosave_cells.h"
#include "app/bay_releases.h"
#include "app/bitstream_programmer.h"
#include "app/built_core.h"
#include "app/board_ops.h"
#include "app/cheat_blob_cell.h"
#include "app/cheat_catalog_cell.h"
#include "app/cheat_link.h"
#include "app/cmd_fifo.h"
#include "app/info_notice.h"
#include "app/pcm/companion_host.h"
#include "app/conf_str_cell.h"
#include "app/core_frame_counter.h"
#include "app/core_input_binding.h"
#include "app/core_input_facts.h"
#include "app/core_frame_record.h"
#include "app/aperture_window_map.h"
#include "app/event.h"
#include "app/fabric_state.h"
#include "app/frame_demand.h"
#include "app/input/capture_arm.h"
#include "app/input/capture_hit.h"
#include "app/input/launcher_key_bridge.h"
#include "app/input/input_gates_cell.h"
#include "app/input/input_main.h"
#include "app/input/input_pipeline.h"
#include "app/input/host_led_watch.h"
#include "app/identity_record.h"
#include "app/ini_parse.h"
#include "app/ladder_cell.h"
#include "app/launcher/launcher_demand.h"
#include "app/launcher_state.h"
#include "app/link_router.h"
#include "app/link_rx_channel.h"
#include "app/link_session.h"
#include "app/input/joymap_ends.h"
#include "app/input/key_focus.h"
#include "app/link_tx_channel.h"
#include "app/log_lane.h"
#include "app/lw_osd_endpoint.h"
#include "app/ocram_osd_endpoint.h"
#include "app/osd_endpoint.h"
#include "app/input/lw_pad_endpoint.h"
#include "app/input/raw_key_edge.h"
#include "app/input/rumble_players_cell.h"
#include "app/rumble_levels.h"
#include "app/run_policy.h"
#include "app/disk_relays.h"
#include "app/save_upload_relay.h"
#include "app/switch_park.h"
#include "app/pcm/mailbox_relay.h"
#include "app/osd_grant.h"
#include "app/osd_route.h"
#include "app/osd_wire.h"
#include "app/pad_grant.h"
#include "app/pad_route.h"
#include "app/pcm/pcm_main.h"
#include "app/pcm/pcm_ring_feeder.h"
#include "app/save_state_attach.h"
#include "app/save_state_facts.h"
#include "app/capture/scaler_frame_source.h"
#include "app/screenshot_queue.h"
#include "app/sector_grant.h"
#include "app/sector_route.h"
#include "app/session_owner.h"
#include "app/sys_grant.h"
#include "app/sys_route.h"
#include "app/share_grant.h"
#include "app/share_lane.h"
#include "app/link_session_parts.h"
#include "app/recents/ui_write_lane.h"
#include "app/uart_mode.h"
#include "app/fixed_output_geometry.h"
#include "app/video_pump.h"
#include "hal/fb_scanout.h"
#include "app/window_job_service.h"
#include "boot_parts.h"
#include "capture_block.h"
#include "cores/save_copy_level.h"
#include "cores/mount_reads.h"
#include "cores/remount_asked.h"
#include "disc_io_block.h"
#include "hal/fpga_memory.h"
#include "hal/hdmi_int_level.h"
#include "hal/thread_map.h"
#include "input_block.h"
#include "infra/xthread/coalesced_kick.h"
#include "infra/xthread/diag_log.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/xthread/park_fds.h"
#include "infra/xthread/polled.h"
#include "infra/seat.h"
#include "infra/prelude.h"
#include "infra/xthread/telemetry.h"
#include "infra/unique_fd.h"
#include "infra/xthread/wake_flag.h"
#include "board_reset.h"
#include "nic_block.h"
#include "open_verdict.h"
#include "os/clock.h"
#include "os/epoll_set.h"
#include "os/monotonic_clock.h"
#include "proto/link/status_snapshot.h"
#include "proto/osd_surface.h"
#include "reactor/core_state.h"
#include "reactor/frame_clock.h"
#include "reactor/frame_main.h"
#include "pcm_block.h"
#include "svc/disc/chd_prefetch.h"
#include "svc/disc/disc_read_service.h"
#include "svc/disc/disc_store.h"
#include "svc/io_main.h"
#include "svc/io_pass.h"
#include "svc/disc/prefetch_main.h"
#include "svc/file_slot_backend.h"
#include "svc/save_stage_keeper.h"
#include "svc/storage_service.h"
#include "svc/disc/unbound_disc.h"
#include "svc/input/deadzone_rule.h"
#include "surface_block.h"
#include "thread_assembly.h"

namespace mister::fw {

class DeviceBlock {
    TASTY_SEAT_EXEMPT(boot);

public:
    struct Parts {

        struct Wires {
            xthread::DiagLog& diag;
            os::MonotonicClock& clock;
            xthread::WakeFlag& main_wake;
            xthread::WakeFlag& main_stop;
            xthread::WakeFlag& ui_wake;
            xthread::WakeFlag& io_wake;
            app::recents::UiWriteLane& ui_writes;
            app::LinkTxChannel<SeatTag::Ui>& ui_inbox;
            app::VideoPump& video;

            hal::IFbScanout& scanout;

            const app::IOutputGeometry& output;

            app::input::KeyFocusCell& key_focus;
            app::CoreInputBinding& core_input;
            const app::input::JoyMapEnds& joymap;
            app::input::MenuKeyInbox& menu_keys;
            app::OsdWire& osd;
            app::EventQueue<SeatTag::RT>& events;
            app::EventQueue<SeatTag::Main>& owner_events;
            app::CoreFrameCounter& frames;
            app::input::InputEmit& input_emit;

            infra::OptRef<const reactor::FrameCell> vsync{};

            infra::OptRef<const os::EpollSet> main_doorbells{};
        };

        struct Cells {
            app::ConfigCell& config;
            app::ConfStrCell& conf_str;
            app::CheatBlobCell& cheat_blob;
            app::CheatCatalogCell& cheat_catalog;
            app::CheatLink& cheat_link;
            app::SaveStateAttach::AskInbox& states_asks;
            app::SaveStateFactsCell& states_facts;
            cores::SaveCopyCell& save_copy;
            app::ApertureWindowMap<seat_owner::Io>& io_windows;
            app::ApertureWindowMap<seat_owner::Ui>& ui_windows;
            app::FrameDemandCell& frame_demand;
            app::CoreFrameCell& core_frames;

            app::IniCell& ini;

            xthread::WakeFlag& disk_activity;

            app::MenuFocusCell& menu_focus;

            const app::InfoNoticeCell& info_notices;
        };

        struct SessionFacts {
            app::LinkSession& link;
            app::SessionOwner& owner;
        };

        struct Frontend {
            infra::OptRef<app::launcher::LauncherDemandCell> launcher_demand{};
            infra::OptRef<xthread::WakeFlag> launcher_wake{};
            infra::OptRef<const app::LauncherStateCell> launcher_state{};
            infra::OptRef<app::input::LauncherKeyBridge> launcher_keys{};
            bool grants_uart = false;

            app::RunPolicy policy{};
        };

        struct Seats {
            ThreadAssembly::SeatMains& mains;
            DiagSampler& diag;

            infra::OptRef<app::SaveStateAttach> save_states{};
        };

        Wires wires;
        Cells cells;
        SessionFacts session;
    };

    [[nodiscard]] Parts parts() noexcept;

    [[nodiscard]] infra::OptRef<app::UartModeController::Handoffs> uart_handoffs() noexcept;

    DeviceBlock(const BootParts& plat, app::IStopSignal& stop, const Parts::Frontend& front);
    DeviceBlock(const DeviceBlock&) = delete;
    DeviceBlock& operator=(const DeviceBlock&) = delete;

    void open_wires(const BootParts& plat) noexcept;

    void open_seats(const BootParts& plat, const Parts::Seats& seats) noexcept;

    void grant_pauses(const ThreadAssembly::SeatMains& mains, infra::OptRef<UiMain> ui) noexcept;

    void grant_pause(SeatTag seat, xthread::PauseLatch& latch) noexcept;

    [[nodiscard]] DiagSampler::DeviceCells diag_sources(const BootParts& plat) noexcept;

    [[nodiscard]] DiagSampler::Services diag_services() noexcept;

    [[nodiscard]] svc::SaveStageOrders& save_stage_orders() noexcept;
    [[nodiscard]] const svc::SaveStageCell& save_stage_cell() const noexcept;

    void latch_input(std::span<const svc::input::DeadzoneRule> deadzones, bool rumble) noexcept;

    OpenVerdict& verdict() noexcept { return opened_; }

    [[nodiscard]] const OpenVerdict& verdict() const noexcept { return opened_; }

    std::optional<app::CmdFifo> open_cmd_fifo(
        const BootParts& plat,
        app::ICmdVerbSink& route
    ) noexcept;

    [[nodiscard]] app::LinkSession& link_session() noexcept { return session_; }

    [[nodiscard]] app::SessionOwner& owner() noexcept { return owner_; }

    [[nodiscard]] xthread::WakeFlag& main_wake() noexcept { return main_wake_; }

    [[nodiscard]] xthread::WakeFlag& main_stop() noexcept { return main_stop_; }

    [[nodiscard]] xthread::WakeFlag& ui_wake() noexcept { return ui_wake_; }

    [[nodiscard]] xthread::WakeFlag& disk_activity() noexcept { return disk_activity_; }

    [[nodiscard]] xthread::DiagLog& diag_log() noexcept { return diag_log_; }

    [[nodiscard]] os::MonotonicClock& clock() noexcept { return clock_; }

    [[nodiscard]] app::LinkTxChannel<SeatTag::Ui>& ui_inbox() noexcept { return ui_inbox_; }

    [[nodiscard]] app::LinkRxChannel<SeatTag::Ui>& ui_rx() noexcept { return ui_rx_; }

    [[nodiscard]] app::EventQueue<SeatTag::RT>& events() noexcept { return events_; }

    [[nodiscard]] app::EventQueue<SeatTag::Main>& owner_events() noexcept { return owner_events_; }

    [[nodiscard]] app::recents::UiWriteLane& ui_writes() noexcept { return ui_writes_; }

    [[nodiscard]] app::input::MenuKeyInbox& menu_keys() noexcept { return menu_keys_; }

    [[nodiscard]] app::VideoPump& video_pump() noexcept { return video_pump_; }

    [[nodiscard]] hal::IFbScanout& scanout() noexcept { return *scanout_; }

    [[nodiscard]] const app::IOutputGeometry& output_geometry() const noexcept {
        return app::output_geometry(fixed_output_, video_pump_);
    }

    [[nodiscard]] app::input::InputEmit& input_emit() noexcept { return input_.parts().emit; }

    [[nodiscard]] xthread::CoalescedKick<SeatTag::Input, SeatTag::RT>& rt_input_kick() noexcept {
        return input_.parts().rt_kick;
    }

    [[nodiscard]] app::OsdWire& osd_wire() noexcept { return surface_.wire(); }

    [[nodiscard]] app::OsdEndpoints osd_endpoints() noexcept { return surface_.endpoints(); }

    [[nodiscard]] app::CoreFrameCounter& frame_counter() noexcept { return frame_counter_; }

    [[nodiscard]] app::ScreenshotQueue& shots() noexcept { return capture_.parts().shots; }

    [[nodiscard]] InputBlock& input() noexcept { return input_; }

    [[nodiscard]] const InputBlock& input() const noexcept { return input_; }

    [[nodiscard]] PcmBlock& pcm() noexcept { return pcm_; }

    [[nodiscard]] const PcmBlock& pcm() const noexcept { return pcm_; }

    [[nodiscard]] DiscIoBlock& disc_io() noexcept { return disc_io_; }

    [[nodiscard]] const DiscIoBlock& disc_io() const noexcept { return disc_io_; }

    [[nodiscard]] CaptureBlock& capture() noexcept { return capture_; }

    [[nodiscard]] const CaptureBlock& capture() const noexcept { return capture_; }

    [[nodiscard]] SurfaceBlock& surface() noexcept { return surface_; }

    [[nodiscard]] const SurfaceBlock& surface() const noexcept { return surface_; }

    [[nodiscard]] NicBlock& nic() noexcept { return nic_; }

private:
    static std::unique_ptr<hal::IFbScanout> choose_scanout(
        const BootParts& plat,
        app::VideoPump& video,
        xthread::WakeFlag& main_wake,
        OpenVerdict& verdict
    );
    static std::unique_ptr<reactor::FrameClock> open_frame_clock(
        const char* vsync_device,
        const os::IClock& clock,
        OpenVerdict& verdict
    );
    [[nodiscard]] std::optional<os::EpollSet> open_io_doorbells_();
    [[nodiscard]] infra::OptRef<const os::EpollSet> io_doorbell_set_() noexcept;
    [[nodiscard]] std::optional<os::EpollSet> open_main_doorbells_();
    [[nodiscard]] infra::OptRef<const os::EpollSet> main_doorbell_set_() noexcept;

    [[nodiscard]] app::LinkSessionParts::Services services_() noexcept;

    template <class Row>
    void grant_if_latched_(const ThreadAssembly::SeatMains& mains) noexcept;
    template <class... Rows>
    void grant_latched_(const ThreadAssembly::SeatMains& mains, SeatList<Rows...>) noexcept;

    OpenVerdict opened_{};

    const hal::ThreadMap& threads_;

    xthread::DiagLog diag_log_;
    xthread::WakeFlag io_wake_;
    xthread::WakeFlag disk_activity_;
    std::optional<os::EpollSet> io_doorbells_;
    std::optional<os::EpollSet> main_doorbells_;

    app::SectorGrantCell sector_grant_{};
    app::SectorRouteCell sector_route_{};
    app::SectorLeaseCell sector_lease_{};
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
    svc::disc::UnboundDisc unbound_discs_{};
    app::DiskRelays disk_relays_{io_wake_};
    hal::PinLevelCell pin_levels_{};
    hal::HdmiIntLevel hdmi_level_{pin_levels_};

    app::EventQueue<SeatTag::RT> events_;
    app::EventQueue<SeatTag::Main> owner_events_;
    static_assert(
        !std::is_same_v<decltype(events_), decltype(owner_events_)>,
        "the two EventQueues are one per producer seat and never interchangeable"
    );
    os::MonotonicClock clock_;
    app::LinkTxChannel<SeatTag::Ui> ui_inbox_;

    xthread::WakeFlag edge_reset_;
    xthread::WakeFlag hotplug_;
    xthread::WakeFlag input_ctrl_;
    app::IniCell ini_cell_{};
    app::LinkRxChannel<SeatTag::Input> input_rx_;

    xthread::WakeFlag main_wake_;
    xthread::WakeFlag main_stop_{};
    app::LinkTxChannel<SeatTag::Main> main_inbox_;
    app::FabricCell fabric_cell_{};
    app::SwitchPark switch_park_{main_wake_};
    app::LinkRxChannel<SeatTag::Main> main_rx_;
    app::LinkRxChannel<SeatTag::Ui> ui_rx_;

    xthread::WakeFlag ui_wake_;
    app::input::MenuKeyInbox menu_keys_{ui_wake_};
    app::UartModeController::Handoffs uart_handoffs_{ui_wake_};

    app::LinkRouter link_router_;

    app::recents::UiWriteLane ui_writes_;

    InputBlock input_;
    app::VideoPump video_pump_;
    std::optional<app::FixedOutputGeometry> fixed_output_;
    std::unique_ptr<hal::IFbScanout> scanout_;
    std::unique_ptr<reactor::FrameClock> frame_;
    std::optional<reactor::FrameMain> frame_main_;
    PcmBlock pcm_;
    DiscIoBlock disc_io_;
    CaptureBlock capture_;
    SurfaceBlock surface_;

    app::ConfigCell config_cell_;
    app::IdentityRecordCell identity_record_cell_;
    app::ConfStrCell conf_str_cell_;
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
    app::CheatLink cheat_link_{cheat_blob_};
    app::CoreBay bay_{};
    app::BayReleasesCell bay_releases_{};
    BoardReset board_reset_;
    app::MainLogLane main_log_lane_;

    const app::LinkSessionParts parts_;
    app::LinkSession session_;
    app::BitstreamProgrammer bitstream_;
    app::ApertureWindowMap<seat_owner::Main> window_map_;
    app::ApertureWindowMap<seat_owner::Ui> ui_window_map_;
    static_assert(
        !std::is_same_v<decltype(window_map_), decltype(ui_window_map_)>,
        "one window map per mapping seat; no instance is shared between two"
    );
    NicBlock nic_;
    app::SessionOwner owner_;

    app::FrameDemandCell frame_demand_{};
    app::CoreFrameCell core_frames_{};
    app::CoreFrameCounter frame_counter_;
};

}
