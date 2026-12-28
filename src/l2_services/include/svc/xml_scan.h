// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

namespace mister::svc::xml {

[[nodiscard]] std::string_view rbf_text(std::string_view xml) noexcept;

}
