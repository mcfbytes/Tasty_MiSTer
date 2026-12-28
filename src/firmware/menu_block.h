// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "api_block.h"
#include "api_desk.h"
#include "app/fb_terminal_host.h"
#include "app/hd/hd_renderer_fault.h"
#include "app/hps_framebuffer.h"
#include "app/launcher/launcher_screen.h"
#include "app/map_save_verdict.h"
#include "app/mgl_pump.h"
#include "app/cd_save_notices.h"
#include "app/mlink_mt32_link.h"
#include "app/mt32_usb_desk.h"
#include "app/save_state_attach.h"
#include "boot_facts.h"
#include "boot_parts.h"
#include "connect_block.h"
#include "device_block.h"
#include "hd_osd_block.h"
#include "host_facts.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "launcher_block.h"
#include "menu_info_sink.h"
#include "os/ui_vt_switch.h"
#include "session_mode.h"
#include "stores_block.h"
#include "svc/config_snapshot.h"
#include "ui/event_trace.h"
#include "ui/menu_model.h"
#include "ui/settings/settings_port.h"
#include "ui/controller_port.h"
#include "ui/core_port.h"
#include "ui/status_port.h"
#include "ui/ui_round.h"
#include "ui/vfs_browse_source.h"
#include "ui_config_latch.h"
#include "ui_sink.h"

namespace mister::os {
class IClock;
class ProcessTitle;
}

namespace mister::fw {

struct MenuWires;

class MenuBlock final : public SessionMode::Face {
    TASTY_SEAT_EXEMPT(boot);

public:
    MenuBlock(
        const BootParts& plat,
        const DeviceBlock::Parts& parts,
        OpenVerdict& verdict,
        LauncherBlock& launcher,
        MenuWires& wires,
        infra::OptRef<os::ProcessTitle> title
    );
    MenuBlock(const MenuBlock&) = delete;
    MenuBlock& operator=(const MenuBlock&) = delete;

    [[nodiscard]] Parts parts() noexcept override;

private:
    void on_open() noexcept override;
    void on_route_pages(app::ICmdVerbSink& route) noexcept override;
    void on_latch(const svc::ConfigSnapshot& c) noexcept override;
    [[nodiscard]] std::optional<app::hd::HdOsdMain> on_make_hd_main(
        const MainCx& cx
    ) noexcept override;
    [[nodiscard]] std::optional<app::connect::ConnectMain> on_make_connect_main(
        const MainCx& cx
    ) noexcept override;
    [[nodiscard]] std::optional<app::api::ApiMain> on_make_api_main(
        const MainCx& cx
    ) noexcept override;
    void on_lend_to_api(
        app::ScreenshotPump& shots,
        const app::ReplayStatusCell& replay
    ) noexcept override;

    const os::IClock& clock_;
    const char* diag_path_;
    ui::EventTrace trace_;
    StoresBlock stores_;

    app::MapSaveVerdict map_saves_;
    app::MglPump mgl_pump_;
    app::HpsFramebuffer hps_fb_;
    os::UiVtSwitch ui_vt_switch_;
    app::FbTerminalHost fb_terminal_host_;
    ui::VfsBrowseSource browse_source_;
    app::MlinkMt32Link mt32_link_;
    app::Mt32UsbDesk mt32_;

    ConnectBlock connect_;

    UiConfigLatch config_latch_;

    ui::SettingsPort settings_;

    ui::ControllerPort controllers_;

    ui::MenuModel ui_model_;

    ui::CorePort core_;
    ui::PageContext ui_context_;

    ApiDesk api_desk_;

    MenuInfoSink info_sink_{ui_model_, ui_context_, api_desk_};
    app::CdSaveNotices cd_notices_;
    UiSink ui_sink_;

    HdOsdBlock hd_;

    const app::hd::HdFatalCell& hd_fatal_;

    ui::StatusPort status_;

    HostFacts host_facts_;
    ui::UiRound ui_round_;

    app::SaveStateAttach save_states_;
    app::launcher::LauncherScreen launcher_screen_;
    ApiBlock api_;
};

}
