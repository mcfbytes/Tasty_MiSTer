// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "infra/error.h"
#include "infra/prelude.h"
#include "os/types.h"

namespace mister::os::vt_ops {

[[nodiscard]] std::optional<VtNumber> active() noexcept;
[[nodiscard]] Ex<void> activate(VtNumber vt) noexcept;
void blank(VtNumber vt) noexcept;
void restore_text(VtNumber vt) noexcept;
[[nodiscard]] std::optional<bool> text_mode(VtNumber vt) noexcept;

void graphics(VtNumber vt) noexcept;
void text(VtNumber vt) noexcept;
void cursor(VtNumber vt, bool shown) noexcept;

}
