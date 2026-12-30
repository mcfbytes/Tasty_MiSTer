// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>

#include "proto/types.h"

namespace mister::cores::mac {

struct MacCdAsk {
    std::byte op{};
    std::byte a{};
    std::byte b{};

    [[nodiscard]] static constexpr MacCdAsk of(proto::BlockCount past_window) noexcept {
        constexpr unsigned kByte = 8;
        return MacCdAsk{
            .op = static_cast<std::byte>(past_window.v >> (2 * kByte)),
            .a = static_cast<std::byte>(past_window.v >> kByte),
            .b = static_cast<std::byte>(past_window.v)
        };
    }
};

}
