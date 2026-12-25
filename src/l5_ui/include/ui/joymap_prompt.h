// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>
#include <vector>

#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "ui/blob_word.h"

namespace mister::ui {

enum class MapScope : std::uint8_t { System, Core };

enum class PromptKind : std::uint8_t { Button, Alt, Axis, Menu, DpadTest, StickTest };

struct JoyMapPrompt {
    BlobWord word{};
    FixedStr<32, StrFit::Clip> name{};
    PromptKind kind = PromptKind::Button;

    std::string_view text() const noexcept { return name.view(); }
};

[[nodiscard]] std::vector<JoyMapPrompt> build_joymap_prompts(
    MapScope scope,
    std::string_view j_names
);

[[nodiscard]] std::vector<JoyMapPrompt> asked_core_prompts(std::string_view j_names);

}
