// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/info_origin.h"
#include "app/info_plane.h"
#include "app/core_name.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "ui/osd_tree.h"

namespace mister::ui {

struct SessionFacts {
    TASTY_SEAT_RESIDENT(Ui);

    bool core_loaded = false;
    bool front_end = false;

    bool departed = false;

    app::CoreName core_dir{};

    bool hd_switchable = false;

    proto::OsdMask sdram_cfg{};

    bool console_view = false;

    bool fb_terminal = false;

    OsdTree tree = OsdTree::Classic;

    proto::OsdRow info_origin{app::kInfoOriginY};

    proto::BindGeneration conf_gen{};

    std::optional<app::InfoPlane> info_plane{};

    bool autosave = false;

    [[nodiscard]] bool front_end_live() const noexcept { return front_end && !departed; }

    [[nodiscard]] bool offers_scripts() const noexcept { return !core_loaded; }

    [[nodiscard]] bool shows_hd_switch() const noexcept {
        return hd_switchable && tree == OsdTree::Classic;
    }
};

}
