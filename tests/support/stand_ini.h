// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "app/core_mode_cell.h"
#include "app/ini_cell.h"
#include "app/ini_parse.h"
#include "app/video_ini_cell.h"
#include "infra/seat.h"
#include "svc/config_parser.h"
#include "svc/config_snapshot.h"

namespace mister::testing {

inline const app::IniCell kStandIniCell{};

inline const app::VideoIniCell kStandVideoIniCell{};

inline app::CoreModeCell stand_core_mode_cell{};

class StandVideoIni {
public:
    void publish(std::string_view text, std::string_view core = {}) {
        const svc::config_parser::PassNames names{.core_name = core};
        body_.cfg = app::parse_ini_text(text, names, svc::ConfigSnapshot{});
        const SeatScope main{SeatTag::Main};
        cell_.publish(body_);
    }

    [[nodiscard]] const app::VideoIniCell& cell() const noexcept { return cell_; }

private:
    app::VideoIniSnapshot body_{};
    app::VideoIniCell cell_{};
};

}
