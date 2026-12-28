// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>

#include "infra/fixed_str.h"
#include "infra/prelude.h"

namespace mister::svc::input {

enum class InputNoticeKind : std::uint8_t { Autofire, KbdEmu, MouseEmu, GunMode, DialMode };

inline constexpr std::size_t kNoticeChars = 64;

struct InputNotice {
    InputNoticeKind kind = InputNoticeKind::Autofire;
    FixedStr<kNoticeChars, StrFit::Clip> text{};
};

}
