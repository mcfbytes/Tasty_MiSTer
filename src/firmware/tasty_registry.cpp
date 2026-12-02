// SPDX-License-Identifier: GPL-3.0-or-later
#include "tasty_registry.h"

#include <string_view>

#include "cores/tas/movie_system.h"
#include "cores/registry.h"

namespace mister::fw {

bool tasty_plays(std::string_view conf_str_name) noexcept {
    if (conf_str_name.empty())
        return false;
    if (cores::tas::movie_system_plays(conf_str_name))
        return true;
    const auto row = cores::find_core(conf_str_name);
    return row && row->profile.tasty_playable;
}

}
