// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string_view>

#include "app/image_tools.h"
#include "ui/page_call.h"
#include "ui/transition.h"

namespace mister::ui {

[[nodiscard]] std::string_view missing_tool_help(app::ImageTool tool) noexcept;

[[nodiscard]] std::optional<Transition> open_missing_tool_notice(PageCall& at, app::ImageTool tool);

}
