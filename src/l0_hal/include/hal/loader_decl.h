// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <span>
#include <string_view>

#include "hal/base_generation.h"
#include "hal/fact.h"

namespace mister::hal {

struct LoaderDecl {
    std::string_view trigger;
    std::string_view state;
    std::string_view stage_dir;
    std::string_view generation;
    Fact<std::chrono::milliseconds> quiesce;
    Fact<std::chrono::milliseconds> settle;
    std::span<const BaseGeneration> generations;

    std::string_view cmdline = {};
    std::string_view boot_core_word = {};
};

}
