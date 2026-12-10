// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/hd/page_description.h"
#include "app/input/device_roster.h"
#include "infra/message_sum.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/types.h"
#include "ui/engine_core.h"
#include "ui/engine_map_docs.h"
#include "ui/hd_advanced_buttons_plan.h"
#include "ui/hd_advanced_edit_plan.h"
#include "ui/hd_advanced_list_plan.h"
#include "ui/hd_engine_pick_plan.h"
#include "ui/hd_engine_plan.h"
#include "ui/hd_plan.h"
#include "ui/joymap_page.h"
