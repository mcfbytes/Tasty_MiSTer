// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/tally.h"

namespace mister::svc::connect {

struct BtCounters {
    infra::Tally open_errors{};
    infra::Tally send_errors{};
    infra::Tally decode_errors{};
    infra::Tally agent_errors{};
    infra::Tally retire_refusals{};
};

}
