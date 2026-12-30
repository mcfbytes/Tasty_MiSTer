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
#include "app/diag_counters.h"
#include "app/cmd_fifo.h"
#include "app/info_notice.h"
#include "app/pcm/companion_host.h"
#include "app/conf_str_cell.h"
#include "app/config_value_cell.h"
#include "app/core_frame_counter.h"
#include "app/core_input_binding.h"
#include "app/core_input_facts.h"
#include "app/core_frame_record.h"
#include "app/core_notice.h"
#include "app/aperture_window_map.h"
#include "app/event.h"
#include "app/fabric_state.h"
#include "app/frame_demand.h"
#include "app/input/bt_idle_cell.h"
#include "app/input/capture_arm.h"
#include "app/input/capture_hit.h"
#include "app/input/launcher_key_bridge.h"
#include "app/input/input_gates_cell.h"
#include "app/input/input_main.h"
#include "app/input/input_sample.h"
#include "app/input/host_led_watch.h"
#include "app/identity_record.h"
#include "app/ini_parse.h"
#include "app/ini_problems.h"
#include "app/ladder_cell.h"
#include "app/launcher/launcher_demand.h"
#include "app/launcher_state.h"
#include "app/link_router.h"
#include "app/link_rx_channel.h"
#include "app/link_session.h"
#include "app/input/device_roster.h"
#include "app/input/input_notice.h"
#include "app/input/held_keys_cell.h"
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
#include "app/option_cell.h"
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
#include "app/owner_cells.h"
#include "app/session_owner.h"
#include "app/sys_grant.h"
#include "app/sys_route.h"
#include "app/share_grant.h"
#include "app/share_lane.h"
#include "app/link_session_parts.h"
#include "app/recents/ui_write_lane.h"
#include "app/doc_read_lane.h"
#include "app/uart_mode.h"
#include "app/fixed_output_geometry.h"
#include "app/video_pump.h"
#include "app/video_wire.h"
#include "app/video_wire_cells.h"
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
#include "infra/xthread/park_wake.h"
#include "infra/xthread/wake_flag.h"
#include "board_reset.h"
#include "diag_sampler.h"
#include "frame_main_factory.h"
#include "ground.h"
#include "io_riders.h"
#include "main_cx.h"
#include "wires.h"
#include "nic_block.h"
#include "os/clock.h"
#include "os/epoll_set.h"
#include "os/monotonic_clock.h"
#include "proto/link/status_snapshot.h"
#include "proto/osd_surface.h"
#include "proto/status_cell.h"
#include "reactor/core_state.h"
#include "reactor/frame_clock.h"
#include "reactor/frame_main.h"
#include "pcm_block.h"
#include "svc/disc/prefetch_wires.h"
#include "svc/disc/disc_read_service.h"
#include "svc/disc/disc_store.h"
#include "svc/io_main.h"
#include "svc/io_pass.h"
#include "svc/disc/prefetch_main.h"
#include "svc/file_slot_backend.h"
#include "svc/nic_status.h"
#include "svc/storage_service.h"
#include "surface_block.h"

namespace mister::fw {

class DeviceBlock {
    TASTY_SEAT_EXEMPT(boot);

public:
    struct Parts {

        struct Wires {
            xthread::DiagLog& diag;
            os::MonotonicClock& clock;
            xthread::WakeRef<SeatTag::Main> main_wake;
            xthread::WakeFlag& main_stop;
            xthread::WakeRef<SeatTag::Ui> ui_wake;
            xthread::WakeRef<SeatTag::Io> io_wake;
            app::recents::UiWriteLane& ui_writes;
            app::DocReadLane& doc_reads;
            app::LinkTxChannel<SeatTag::Ui>& ui_inbox;
            app::UiRequestRing& ui_requests;
            app::VideoPump& video;

            hal::IFbScanout& scanout;

            const app::IOutputGeometry& output;

            app::input::KeyFocusCell& key_focus;
            app::CoreInputBinding& core_input;
            const app::input::JoyMapEnds& joymap;

            const app::input::DeviceRosterCell& device_roster;
            xthread::WakeFlag& players_reset;
            const app::input::BtIdleCell& bt_idle;
            const app::input::InputNoticeCell& input_notice;
            app::input::MenuKeyInbox& menu_keys;
            app::OsdWire& osd;
            app::EventQueue<SeatTag::RT>& events;
            app::EventQueue<SeatTag::Main>& owner_events;
            app::CoreFrameCounter& frames;
            app::input::InputEmit& input_emit;

            infra::OptRef<const reactor::FrameCell> vsync{};

            infra::OptRef<const os::EpollSet> main_doorbells{};

            proto::StatusCell& status;
            app::OptionCell& option;

            const app::ConfigValueCell& config_value;

            app::HostVitalsChannel& host_vitals;
            app::ServicesViewCell& services_view;

            app::SlotOccupancyCell& slot_occupancy;

            const app::BootcoreCell& bootcore;
            app::LoadChoiceCell& load_choice;
            app::UartViewCell& uart_view;
            const app::ManifestCell& manifest;

            const app::DiagCountersCell& diag_counters;
        };

        struct Cells {
            const app::VideoPumpCells& video;
            const app::VideoWireCells& video_wire;
            const app::LinkSessionCells& link;
            const app::OwnerCells& owner;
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

            const app::IniProblemsCell& ini_problems;

            xthread::WakeFlag& disk_activity;

            app::MenuFocusCell& menu_focus;

            const app::InfoNoticeCell& info_notices;

            infra::OptRef<const app::DiskNoticeCell> disk_notices;
            const app::CartNoticeCell& cart_notices;
            const app::TapeCell& tape;

            const svc::NicStatusCell& nic_status;

            infra::OptRef<const app::DriveTallyCell> cd_tally;
        };

        struct SessionFacts {
            app::SessionOwner& owner;
        };

        struct Frontend {
            infra::OptRef<app::launcher::LauncherDemandCell> launcher_demand{};
            std::optional<xthread::WakeRef<SeatTag::Launcher>> launcher_wake{};
            infra::OptRef<const app::LauncherStateCell> launcher_state{};
            infra::OptRef<app::input::LauncherKeyBridge> launcher_keys{};
            bool grants_uart = false;

            app::RunPolicy policy{};
        };

        Ground& ground;
        Wires wires;
        Cells cells;
        SessionFacts session;
    };

    [[nodiscard]] Parts parts() noexcept;

    [[nodiscard]] infra::OptRef<app::UartModeController::Handoffs> uart_handoffs() noexcept;

    DeviceBlock(
        const BootParts& plat,
        app::IStopSignal& stop,
        const Parts::Frontend& front,
        Ground& ground,
        mister::fw::Wires& wires
    );
    DeviceBlock(const DeviceBlock&) = delete;
    DeviceBlock& operator=(const DeviceBlock&) = delete;

    void open_wires(const BootParts& plat) noexcept;

    [[nodiscard]] std::optional<reactor::FrameMain> make_frame_main(const MainCx& cx) noexcept;
    [[nodiscard]] std::optional<app::input::InputMain> make_input_main(const MainCx& cx) noexcept;
    [[nodiscard]] std::optional<app::pcm::PcmMain> make_pcm_main(const MainCx& cx) noexcept;
    [[nodiscard]] std::optional<svc::disc::PrefetchMain> make_prefetch_main(
        const MainCx& cx
    ) noexcept;
    [[nodiscard]] std::optional<svc::IoMain> make_io_main(
        const MainCx& cx,
        const IoRiders& riders
    ) noexcept;
    [[nodiscard]] std::optional<svc::NicMain> make_nic_main(const MainCx& cx) noexcept;

    void seat_boot_cookie(const BootParts& plat) noexcept;

    [[nodiscard]] DiagSampler::DeviceCells diag_sources(const BootParts& plat) noexcept;

    [[nodiscard]] DiagSampler::Services diag_services() noexcept;

    OpenVerdict& verdict() noexcept { return ground_.verdict; }

    [[nodiscard]] const OpenVerdict& verdict() const noexcept { return ground_.verdict; }

    std::optional<app::CmdFifo> open_cmd_fifo(
        const BootParts& plat,
        app::ICmdVerbSink& route
    ) noexcept;

    [[nodiscard]] app::LinkSession& link_session() noexcept { return session_; }

    [[nodiscard]] app::SessionOwner& owner() noexcept { return owner_; }

    [[nodiscard]] xthread::PauseLatches& pauses() noexcept { return wires_.pauses; }

    [[nodiscard]] xthread::WakeFlag& main_stop() noexcept { return ground_.wakes.main_stop; }

    [[nodiscard]] xthread::WakeFlag& disk_activity() noexcept {
        return ground_.wakes.disk_activity;
    }

    [[nodiscard]] xthread::DiagLog& diag_log() noexcept { return wires_.device.diag_log_; }

    [[nodiscard]] os::MonotonicClock& clock() noexcept { return ground_.clock; }

    [[nodiscard]] app::LinkTxChannel<SeatTag::Ui>& ui_inbox() noexcept {
        return wires_.device.ui_inbox_;
    }

    [[nodiscard]] app::LinkRxChannel<SeatTag::Ui>& ui_rx() noexcept { return wires_.device.ui_rx_; }

    [[nodiscard]] app::EventQueue<SeatTag::RT>& events() noexcept { return wires_.device.events_; }

    [[nodiscard]] app::EventQueue<SeatTag::Main>& owner_events() noexcept {
        return wires_.device.owner_events_;
    }

    [[nodiscard]] app::recents::UiWriteLane& ui_writes() noexcept {
        return wires_.device.ui_writes_;
    }

    [[nodiscard]] app::input::MenuKeyInbox& menu_keys() noexcept {
        return wires_.device.menu_keys_;
    }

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
        const app::IOutputGeometry& output,
        xthread::WakeRef<SeatTag::Main> main_wake,
        OpenVerdict& verdict
    );
    static std::unique_ptr<reactor::FrameClock> open_frame_clock(
        const char* vsync_device,
        const os::IClock& clock,
        OpenVerdict& verdict
    );
    [[nodiscard]] infra::OptRef<const os::EpollSet> io_doorbell_set_() noexcept;
    [[nodiscard]] infra::OptRef<const os::EpollSet> main_doorbell_set_() noexcept;

    [[nodiscard]] app::LinkSessionParts::Services services_() noexcept;

    Ground& ground_;

    Wires& wires_;

    infra::OptRef<app::UartModeController::Handoffs> uart_handoffs_{};

    hal::HdmiIntLevel hdmi_level_;
    app::LinkRouter link_router_;
    app::CheatLink cheat_link_;
    BoardReset board_reset_;

    InputBlock input_;
    app::VideoPump video_pump_;
    std::optional<app::FixedOutputGeometry> fixed_output_;
    std::unique_ptr<hal::IFbScanout> scanout_;
    std::unique_ptr<reactor::FrameClock> frame_;
    PcmBlock pcm_;
    DiscIoBlock disc_io_;
    CaptureBlock capture_;
    SurfaceBlock surface_;
    app::VideoWire video_wire_;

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

    app::CoreFrameCounter frame_counter_;
};

}
