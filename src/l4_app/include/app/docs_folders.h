// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "infra/prelude.h"
#include "svc/types.h"

namespace mister::svc {
class Vfs;
}

namespace mister::app {

class IBrowseSource;

struct ManualAsk {
    std::string_view core;
    std::string_view path;
    svc::Crc32 crc{};
    std::string_view serial{};
    std::string_view cd_core{};
};

[[nodiscard]] std::string docs_of(std::string_view core);

[[nodiscard]] std::string docs_dir_of(const IBrowseSource& storage, std::string_view core);

[[nodiscard]] std::optional<std::string> game_manual_of(
    const IBrowseSource& storage,
    const svc::Vfs& files,
    const ManualAsk& game
);

}
