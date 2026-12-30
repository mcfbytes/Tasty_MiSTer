// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <span>

#include "cores/ide/cdda_port.h"
#include "cores/ide/ide_channel_row.h"
#include "cores/ide/ide_geometry_rule.h"

namespace mister::cores::ide {

struct IdeBus {
    std::span<const IdeChannelRow> channels{};
    const IGeometryRule& geometry;

    std::optional<CddaPort> cdda{};
};

}
