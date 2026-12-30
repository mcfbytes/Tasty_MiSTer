// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

#include "infra/prelude.h"
#include "proto/types.h"

namespace mister::cores {

enum class NoticeHold : std::uint8_t { Info, Error, Summary };

enum class NoticeOver : std::uint8_t { Core, Menu };

struct LoadNotice {
    std::string_view text{};
    NoticeHold hold = NoticeHold::Info;
};

enum class ServantNotice : std::uint8_t { None, WriteError, CartSaved, CartSaveAnswered };

struct TapeProgress {
    FixedStr<28, StrFit::Clip> name{};
    proto::FileOffset at{};
    proto::FileSize size{};
    friend constexpr bool operator==(const TapeProgress&, const TapeProgress&) = default;
};

}
