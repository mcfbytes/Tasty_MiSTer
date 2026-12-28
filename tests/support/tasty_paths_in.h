// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <string_view>

#include "infra/error.h"
#include "tasty_paths.h"

namespace mister::testing {

[[nodiscard]] inline Ex<fw::TastyPaths> tasty_paths_in(std::string_view dir) {
    fw::TastyPaths paths{};
    const std::string base(dir);
    if (!paths.lock.assign(base + "/lock")
        || !paths.pid.assign(base + "/pid")
        || !paths.status.assign(base + "/status"))
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});
    return paths;
}

}
