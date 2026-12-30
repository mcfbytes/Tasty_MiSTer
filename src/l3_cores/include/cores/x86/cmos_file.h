// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "cores/x86/cmos_register.h"
#include "infra/error.h"
#include "infra/prelude.h"

namespace mister::svc {
class Vfs;
}

namespace mister::cores::x86 {

[[nodiscard]] std::string cmos_file_path(std::string_view home, const svc::Vfs& vfs);

[[nodiscard]] Ex<std::vector<std::byte>> read_cmos_bytes(
    const svc::Vfs& vfs,
    std::string_view path
);

[[nodiscard]] std::optional<X86CmosImage> read_cmos_file(
    const svc::Vfs& vfs,
    std::string_view path
);

}
