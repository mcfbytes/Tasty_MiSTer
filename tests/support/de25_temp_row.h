// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <sys/stat.h>

#include <cstdio>
#include <string>
#include <string_view>

#include "hal/board_profile.h"
#include "hal/boards_table.h"
#include "hal/loader_decl.h"
#include "hal/program_feed.h"

namespace mister::testing {

class De25TempRow {
public:
    explicit De25TempRow(const std::string& dir)
        : trigger_(dir + "/load"),
          state_(dir + "/state"),
          stage_(dir + "/firmware"),
          row_(hal::board_by_id(hal::BoardId::De25Nano)) {
        const auto real = row_.program.loader();
        if (!real)
            return;
        ok_ = write_(trigger_, "")
            && write_(state_, "operating\n")
            && ::mkdir(stage_.c_str(), 0700) == 0;
        row_.program = hal::ProgramFeed::kernel_loader(
            {.trigger = trigger_,
             .state = state_,
             .stage_dir = stage_,
             .generation = {},
             .quiesce = real->quiesce,
             .settle = real->settle,
             .generations = real->generations}
        );
    }

    De25TempRow(const De25TempRow&) = delete;
    De25TempRow& operator=(const De25TempRow&) = delete;

    [[nodiscard]] bool ok() const noexcept { return ok_; }

    [[nodiscard]] const hal::BoardProfile& row() const noexcept { return row_; }

    [[nodiscard]] bool loader_under(std::string_view root) const {
        const auto l = row_.program.loader();
        if (!l || root.empty())
            return false;
        const std::string prefix = std::string(root) + "/";
        for (const std::string_view p : {l->trigger, l->state, l->stage_dir})
            if (!p.starts_with(prefix))
                return false;
        return true;
    }

private:
    static bool write_(const std::string& path, std::string_view text) {
        std::FILE* f = std::fopen(path.c_str(), "wb");
        if (f == nullptr)
            return false;
        const bool wrote = std::fwrite(text.data(), 1, text.size(), f) == text.size();
        return std::fclose(f) == 0 && wrote;
    }

    std::string trigger_;
    std::string state_;
    std::string stage_;
    hal::BoardProfile row_;
    bool ok_ = false;
};

}
