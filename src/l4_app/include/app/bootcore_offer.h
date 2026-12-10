// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <type_traits>

#include "app/cmd_verb.h"
#include "app/path_text.h"
#include "app/xml_kind.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "svc/bootcore_match.h"

namespace mister::app {

struct BootcoreOffer {
    bool armed = false;
    PathText path{};
    XmlKind load = XmlKind::Rbf;
    svc::BootcoreKind target = svc::BootcoreKind::CoreName;
    svc::BootcoreDelay delay{};
};

static_assert(std::is_trivially_copyable_v<BootcoreOffer>);

using BootcoreCell = xthread::Telemetry<BootcoreOffer, SeatTag::Main>;

}
