// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "cores/input_sink.h"
#include "proto/pad_word.h"
#include "proto/ps2_frame.h"

namespace mister::cores::minimig {

struct AmigaKeyCode {
    static constexpr std::uint8_t kReleaseBit = 0x80;

    std::uint8_t v = 0;

    [[nodiscard]] constexpr AmigaKeyCode released() const noexcept {
        return AmigaKeyCode{static_cast<std::uint8_t>(v | kReleaseBit)};
    }

    [[nodiscard]] constexpr proto::Ps2Frame frame(KeyUse use = KeyUse::Machine) const noexcept {
        proto::Ps2Frame out{
            .stream = use == KeyUse::Picture ? proto::Ps2Stream::PictureKey
                                             : proto::Ps2Stream::KeyboardFrame,
            .len = 1
        };
        out.bytes[0] = v;
        return out;
    }

    [[nodiscard]] static constexpr std::optional<AmigaKeyCode> of_frame(
        const proto::Ps2Frame& f
    ) noexcept {
        if (f.stream != proto::Ps2Stream::KeyboardFrame || f.len != 1)
            return std::nullopt;
        return AmigaKeyCode{f.bytes.front()};
    }

    [[nodiscard]] constexpr proto::PadWord store_word() const noexcept { return proto::PadWord{v}; }

    friend constexpr bool operator==(AmigaKeyCode, AmigaKeyCode) = default;
};

}
