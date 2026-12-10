// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

#include "svc/input/vid_pid_key.h"

namespace mister::svc::input {

inline constexpr std::size_t kCfgKeyRows = 255;

struct KeyList {
    std::array<VidPidKey, kCfgKeyRows> keys{};

    [[nodiscard]] static KeyList of_cfg(
        std::span<const std::uint32_t, kCfgKeyRows + 1> words
    ) noexcept;

    [[nodiscard]] std::span<const VidPidKey> listed() const noexcept;

    [[nodiscard]] bool empty() const noexcept { return keys.front() == VidPidKey{}; }

    [[nodiscard]] bool lists(VidPidKey key) const noexcept;
};

}
