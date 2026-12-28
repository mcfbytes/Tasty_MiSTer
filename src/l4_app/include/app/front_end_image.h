// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "app/xml_kind.h"

namespace mister::app {

inline constexpr char kFrontEndImageText[] = "menu.rbf";
inline constexpr std::string_view kFrontEndImage = kFrontEndImageText;
[[nodiscard]] bool names_front_end_image(std::string_view rel, XmlKind kind) noexcept;

[[nodiscard]] bool names_sd_root_front_end(std::string_view resolved) noexcept;

}
