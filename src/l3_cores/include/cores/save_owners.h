// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "hal/types.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"
#include "proto/types.h"
#include "proto/uio_opcodes.h"
#include "svc/types.h"

namespace mister::cores {

enum class SaveOwnerKind : std::uint8_t { None, Machine, Rom, Cart };

struct SaveOwner {
    static constexpr std::size_t kIdChars = 32;
    using Id = infra::FixedStr<kIdChars + 1, infra::StrFit::Clip>;

    std::optional<proto::SlotIndex> slot{};
    SaveOwnerKind kind = SaveOwnerKind::None;
    svc::Crc32 crc{};
    Id id{};
};

struct SaveOwnersGen {
    std::uint8_t v = 0;

    [[nodiscard]] static constexpr SaveOwnersGen of_head(hal::LinkWord head) noexcept {
        return SaveOwnersGen{head.high_byte()};
    }

    [[nodiscard]] constexpr hal::LinkWord word() const noexcept { return hal::LinkWord{v}; }

    friend constexpr bool operator==(SaveOwnersGen, SaveOwnersGen) = default;
};

struct SaveOwners {
    TASTY_SEAT_EXEMPT(const_shared);
    static constexpr std::size_t kCount = 3;

    SaveOwnersGen gen{};
    std::array<SaveOwner, kCount> owners{};
};

using SaveOwnersCell = xthread::Telemetry<SaveOwners, SeatTag::Pcm>;

struct SaveOwnersRow {

    using FileOf =
        std::string (*)(const SaveOwners& owners, std::size_t at, std::string_view picked);

    FileOf file_of;
    proto::FileRowId named_by;
    proto::UioOp ack;
};

}
