// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "app/hd/canvas_model.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "svc/types.h"

namespace mister::ui {

[[nodiscard]] std::string_view input_code_name(svc::EvdevCode code) noexcept;

[[nodiscard]] FixedStr<24, StrFit::Clip> input_code_label(svc::EvdevCode code) noexcept;

[[nodiscard]] std::string_view input_axis_name(svc::EvdevCode axis) noexcept;

[[nodiscard]] FixedStr<24, StrFit::Clip> input_axis_label(svc::EvdevCode axis) noexcept;

[[nodiscard]] app::hd::PadPart input_code_part(svc::EvdevCode code) noexcept;

}
