// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <string_view>

#include "cores/pcm_source.h"
#include "cores/servant_grant.h"

namespace mister::cores {

using MakePcmSource =
    std::unique_ptr<IPcmSource> (*)(std::string_view rom_path, const ServantGrant&);

struct PcmSourceRow {
    MakePcmSource make = nullptr;

    [[nodiscard]] constexpr bool declared() const noexcept { return make != nullptr; }
};

}
