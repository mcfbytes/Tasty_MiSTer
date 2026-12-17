// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/status_panes/status_pane_factory.h"

#include <memory>

#include "ui/status_panes/drives_pane.h"
#include "ui/status_panes/ini_problems_pane.h"
#include "ui/status_panes/link_health_pane.h"
#include "ui/status_panes/menu_renderer_pane.h"
#include "ui/status_panes/network_status_pane.h"
#include "ui/status_panes/sound_pane.h"
#include "ui/status_panes/system_pane.h"
#include "ui/status_panes/video_output_pane.h"

namespace mister::ui {

std::unique_ptr<IHdPlan> make_status_pane(const HdPlanInputs& in, StatusPane pane) {
    switch (pane) {
        case StatusPane::NetworkStatus:
            return std::make_unique<NetworkStatusPane>(in);
        case StatusPane::Drives:
            return std::make_unique<DrivesPane>(in);
        case StatusPane::System:
            return std::make_unique<SystemPane>(in);
        case StatusPane::VideoOutput:
            return std::make_unique<VideoOutputPane>(in);
        case StatusPane::Sound:
            return std::make_unique<SoundPane>(in);
        case StatusPane::IniProblems:
            return std::make_unique<IniProblemsPane>(in);
        case StatusPane::LinkHealth:
            return std::make_unique<LinkHealthPane>(in);
        case StatusPane::MenuRenderer:
            return std::make_unique<MenuRendererPane>(in);
        case StatusPane::kCount:
            break;
    }
    return nullptr;
}

}
