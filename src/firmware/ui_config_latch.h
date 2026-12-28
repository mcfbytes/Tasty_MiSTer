// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "app/crt_console.h"
#include "app/hd/hd_osd_ask.h"
#include "app/hd_look.h"
#include "app/hps_framebuffer.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "proto/osd_rotation.h"
#include "svc/config_snapshot.h"
#include "ui/menu_knobs.h"
#include "ui/settings/config_follower.h"

namespace mister::ui {
class MenuModel;
class OsdRenderer;
struct PageContext;
}

namespace mister::app::recents {
class RecentsStore;
}

namespace mister::app::hd {
class HdOsdScreen;
}

namespace mister::fw {

class UiSink;

class UiConfigLatch final : public ui::IConfigFollower {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Targets {
        ui::PageContext& ctx;
        UiSink& sink;
        ui::MenuModel& model;
        app::recents::RecentsStore& recents;
        infra::OptRef<ui::OsdRenderer> renderer{};
        infra::OptRef<app::HpsFramebuffer> fb{};
        infra::OptRef<app::hd::HdOsdScreen> hd{};
    };

    UiConfigLatch() noexcept = default;
    UiConfigLatch(const UiConfigLatch&) = delete;
    UiConfigLatch& operator=(const UiConfigLatch&) = delete;

    void bind(const Targets& to) noexcept { to_.emplace(to); }

    void seed(const svc::ConfigSnapshot& boot);

    void latch_font(std::string_view name);

    void follow(const svc::ConfigSnapshot& cfg) override;

private:
    struct Followed {
        bool bt_reset_before_pair = false;
        proto::OsdRotate osd_rotate = proto::OsdRotate::None;
        bool log_file_entry = false;
        bool screenshot_info = true;
        bool recents = false;
        bool hd_style = false;
        app::HdLook look{};
        app::hd::HdRenderKnobs knobs{};
        ui::MenuKnobs menu{};
        std::string font;
        app::FbShrink fb_shrink{};
        std::optional<app::CrtConsole> crt_console{};
    };

    [[nodiscard]] Followed followed_(const svc::ConfigSnapshot& cfg) const;

    std::optional<Targets> to_{};
    Followed seen_{};
};

}
