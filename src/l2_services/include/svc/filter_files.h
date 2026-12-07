// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace mister::svc {

class Vfs;

enum class FileStep : std::uint8_t { Next, Prev };

struct FilterFiles {
    std::string_view dir;

    [[nodiscard]] std::string step(const Vfs& vfs, std::string_view current, FileStep to) const;

    [[nodiscard]] std::string picker_start(const Vfs& vfs, std::string_view current) const;

    [[nodiscard]] std::string_view strip(std::string_view picked) const noexcept;
};

}
