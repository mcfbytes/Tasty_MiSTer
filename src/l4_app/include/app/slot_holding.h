// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "proto/types.h"

namespace mister::app {

enum class SlotSource : std::uint8_t {
    Empty,
    User,
    Remembered,
    Script,
    Start,
    kCount,
};

struct SlotHolding {
    proto::FileRowId row{proto::FileRowId::file(proto::IoIndex{})};
    SlotSource source = SlotSource::Empty;
    bool read_only = false;
    bool remembered = false;
    FixedStr<128, StrFit::Clip> name{};
    friend constexpr bool operator==(const SlotHolding&, const SlotHolding&) = default;
};

}
