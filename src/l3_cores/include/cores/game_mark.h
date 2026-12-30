// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "svc/types.h"

namespace mister::cores {

struct GameMark {
    bool records = true;
    std::optional<svc::Crc32> crc{};
    FixedStr<8, StrFit::Clip> serial{};

    [[nodiscard]] constexpr GameMark addressed(bool cheats) const noexcept {
        GameMark m = *this;
        if (!m.crc && !cheats)
            m.crc = svc::Crc32{};
        return m;
    }
};

}
