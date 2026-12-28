// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

#include "proto/types.h"

namespace mister::ui {

[[nodiscard]] std::string_view synth_reading(proto::OsdMask mask) noexcept;

}
