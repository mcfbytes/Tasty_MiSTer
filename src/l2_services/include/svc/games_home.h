// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string>
#include <string_view>

namespace mister::svc {

class Vfs;

[[nodiscard]] std::string find_games_dir(std::string_view name, const Vfs& vfs);

[[nodiscard]] std::string games_dir(std::string_view name, const Vfs& vfs);

[[nodiscard]] std::string_view from_root(std::string_view path, const Vfs& vfs) noexcept;

[[nodiscard]] std::string one_spelling(std::string_view path, const Vfs& vfs);

}
