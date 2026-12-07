// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string_view>

#include "app/ui_request.h"

namespace mister::app {

struct BootStart {

    std::optional<UiRequest::LoadCore> load;

    std::string_view companion;
};

}
