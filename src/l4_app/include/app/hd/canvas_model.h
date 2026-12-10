// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "app/hd/axis_bar.h"
#include "app/hd/pad_part.h"
#include "app/hd/pad_parts.h"
#include "app/hd/step_count.h"
#include "app/hd/stick_plot.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"

namespace mister::app::hd {

struct CanvasModel {
    static constexpr std::size_t kBars = 6;

    enum class Kind : std::uint8_t { None, PadPrompt, Tester };
    Kind kind = Kind::None;
    PadParts held{};
    PadPart highlight = PadPart::None;
    StepCount step{};
    std::array<AxisBar, kBars> bars{};
    StickPlot plot{};
    FixedStr<64, StrFit::Clip> prompt{};
    FixedStr<48, StrFit::Clip> device{};
    friend bool operator==(const CanvasModel&, const CanvasModel&) = default;
};

}
