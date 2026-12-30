// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/event_sink.h"
#include "app/hd/hd_osd_status.h"
#include "app/hd/hd_renderer_fault.h"
#include "app/mgl_pump_stats.h"
#include "app/osd_close.h"
#include "app/recents/verdict_sinks.h"
#include "app/ui_page_record.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/xthread/coworker.h"

namespace mister::app {
class HpsFramebuffer;
class IConfigFollower;
class IUiRoundPort;
class MglPump;
class SaveStateAttach;

namespace launcher {
class LauncherScreen;
}
}

namespace mister::fw {

class ModeFace {
    TASTY_SEAT_EXEMPT(boot);

public:
    struct Parts {
        app::IOsdClose& osd_close;
        app::IEventSink& ui_sink;
        infra::OptRef<app::IEventSink> shot_sink{};
        infra::OptRef<app::MglPump> mgl{};
        infra::OptRef<app::HpsFramebuffer> fb{};
        infra::OptRef<app::launcher::LauncherScreen> launcher_screen{};

        infra::OptRef<xthread::ICoworker> terminal{};
        infra::OptRef<xthread::ICoworker> api_desk{};
        infra::OptRef<xthread::ICoworker> mt32{};
        infra::OptRef<xthread::ICoworker> cd_notices{};
        infra::OptRef<app::IUiRoundPort> ui_round{};

        infra::OptRef<app::IConfigFollower> config_follower{};
        infra::OptRef<app::SaveStateAttach> save_states{};

        app::recents::VerdictSinks verdicts{};
        infra::OptRef<const app::UiPageCell> ui_pages{};
        infra::OptRef<const app::hd::HdOsdStatusCell> hd{};
        infra::OptRef<const app::hd::HdFatalCell> hd_fatal{};
        infra::OptRef<const app::MglPumpCell> mgl_stats{};
    };

    virtual ~ModeFace() = default;
    [[nodiscard]] virtual Parts parts() noexcept = 0;

    virtual void open() noexcept = 0;
};

}
