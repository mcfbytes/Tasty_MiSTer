// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <span>
#include <string_view>

#include "infra/error.h"
#include "svc/disk_format_row.h"
#include "svc/gcr_caps.h"

namespace mister::svc {

class Vfs;

[[nodiscard]] Ex<GcrCaps> mounted_caps(
    const Vfs& vfs,
    std::string_view path,
    std::span<const DiskFormatRow> rows
);

}
