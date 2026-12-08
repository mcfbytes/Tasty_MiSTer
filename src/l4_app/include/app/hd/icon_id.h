// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>

#include "infra/message_sum.h"

namespace mister::app::hd {

enum class IconId : std::uint8_t {
    None,
    Folder,
    Archive,
    Up,
    Recent,
    Cores,
    Bluetooth,
    Settings,
    Picture,
    Sound,
    SoundMuted,
    Controller,
    Network,
    Storage,
    MenuPanel,
    System,
    Status,
    Search,
    Changes,
    Warning,
    MarkChanged,
    MarkThisCore,
    MarkOverridden,
    MarkNextCore,
    MarkReboot,
    MarkNotImplemented,
    MarkNotSaved,
    MarkUnsaved,
    kCount,
};

inline constexpr std::size_t kIconCount = infra::ordinal(IconId::kCount);

}
