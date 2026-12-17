// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "svc/core_names.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app {

[[nodiscard]] std::optional<svc::CoreNames> load_core_names(const svc::Vfs& files);

}
