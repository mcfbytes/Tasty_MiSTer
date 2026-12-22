// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <utility>

#include "hal/reg_word.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "proto/disk_protocol.h"

namespace mister::proto {

enum class WordUse : std::uint16_t {
    DiskRequest = 1,
    DiskFifo = 2,
    DiskStanding = 3,
    StageDoorbell = 4,
    StageDone = 5,
    StageBase = 6,
    StageSize = 7,
};

[[nodiscard]] constexpr hal::RegWord wire_word(WordUse use) noexcept {
    return hal::RegWord{std::to_underlying(use)};
}

enum class WordDir : std::uint8_t { Read = 0, Write = 1 };

struct WordRole {
    WordUse use{};
    DiskProtocol protocol = DiskProtocol::None;

    [[nodiscard]] constexpr Error refusal(Errc why, infra::ErrorSite at) const noexcept {
        return wire_word(use).refusal(why, at);
    }

    friend constexpr bool operator==(WordRole, WordRole) = default;
};

}
