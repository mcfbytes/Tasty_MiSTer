// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "app/core_name.h"
#include "app/frame_ticks.h"
#include "app/ini_problems.h"
#include "app/input/device_roster.h"
#include "app/input/input_notice.h"
#include "app/picture_place_desk.h"
#include "app/video_geometry_record.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "svc/resolution.h"
#include "ui/info_window_knobs.h"
#include "ui/page.h"

namespace mister::ui {

struct PageContext;

class InfoWindows {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr std::chrono::seconds kSanityShown{5};

    static constexpr std::chrono::seconds kNoticeShown{2};

    struct Sources {
        std::optional<app::VideoGeometryRecord> video{};
        infra::OptRef<const app::input::DeviceRoster> roster{};
        infra::OptRef<const app::IniProblems> problems{};

        std::optional<svc::input::InputNotice> notice{};

        std::optional<app::PicturePlaceDesk::Ended> picture{};
        bool sanity_check = false;

        bool session = false;
        app::CoreName core{};
    };

    void set_knobs(InfoWindowKnobs k) noexcept { knobs_ = k; }

    [[nodiscard]] InfoWindowKnobs knobs() const noexcept { return knobs_; }

    [[nodiscard]] std::unique_ptr<Page> due(PageContext& ctx, bool menu_open);

    [[nodiscard]] std::unique_ptr<Page> due(const Sources& seen, bool menu_open);

private:
    struct CoreMode {
        svc::Resolution size{};
        bool interlaced = false;
        app::FrameTicks rate{};
        friend constexpr bool operator==(const CoreMode&, const CoreMode&) = default;
    };

    struct Session {
        bool bound = false;
        app::CoreName core{};
        friend bool operator==(const Session&, const Session&) = default;
    };

    [[nodiscard]] std::optional<std::string> sanity_owed_(const Sources& seen, bool menu_open);
    [[nodiscard]] std::optional<std::string> notice_owed_(
        const Sources& seen,
        bool menu_open
    ) const;
    [[nodiscard]] std::optional<std::string> video_owed_(const Sources& seen, bool menu_open);
    [[nodiscard]] std::optional<std::string> pad_owed_(const Sources& seen, bool menu_open);

    InfoWindowKnobs knobs_{};
    app::VideoGeometryCell::Reader geometry_reader_{};
    std::optional<app::VideoGeometryRecord> geometry_{};
    std::optional<Session> session_{};
    std::optional<CoreMode> mode_{};

    std::array<std::optional<svc::KeyHash>, app::input::DeviceRoster::kMaxEntries> shown_{};
};

}
