// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <span>
#include <string_view>

#include "infra/byte_count.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app {

[[nodiscard]] bool card_has_file(const svc::Vfs& files, std::string_view rel);

[[nodiscard]] infra::ByteCount read_card_file(
    const svc::Vfs& files,
    std::string_view rel,
    std::span<std::byte> into
);

}
