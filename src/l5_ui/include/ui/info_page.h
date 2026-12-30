// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>

#include "app/event.h"
#include "ui/page.h"

namespace mister::ui {

using InfoTimeout = std::optional<std::chrono::milliseconds>;

std::unique_ptr<Page> make_info_page(app::InfoId id, InfoTimeout timeout = std::nullopt);

[[nodiscard]] bool info_holds_core_notice(app::InfoId id) noexcept;

std::unique_ptr<Page> make_text_info_page(std::string text, std::chrono::milliseconds timeout);

}
