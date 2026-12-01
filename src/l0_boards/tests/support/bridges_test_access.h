// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <unistd.h>

#include <span>
#include <string>

#include "boards/agilex5/agilex5_bridges.h"
#include "boards/agilex5/agilex5_shell.h"
#include "infra/unique_fd.h"

namespace mister::boards::agilex5 {

struct BridgesTestAccess {

    static void map_over(Bridges& b, const infra::UniqueFd& node) noexcept {
        b.lw_node_.emplace(::dup(node.get()));
    }

    static void maps(Bridges& b, std::span<const ShellMap> maps) noexcept { b.maps_ = maps; }

    static std::string views(const Bridges& b) { return std::string{b.views_.text().view()}; }
};

}
