// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "cores/x86/dos_attr.h"
#include "cores/x86/dos_cursor.h"
#include "cores/x86/dos_open_mode.h"
#include "cores/x86/dos_stamp.h"
#include "cores/x86/long_path.h"
#include "cores/x86/long_pattern.h"
#include "cores/x86/long_share_op.h"
#include "cores/x86/x86_share_key.h"
#include "hal/reg_field.h"
#include "proto/types.h"

namespace mister::cores::x86 {

struct LongShareRequest {

    enum class IfThere : std::uint8_t { Refuse, Open, Empty };
    enum class IfMissing : std::uint8_t { Refuse, Create };

    struct Action {
        using Field = hal::RegField<std::uint16_t>;

        static constexpr Field kExisting{0, 0x0F};
        static constexpr Field kCreate{4, 0x01};
        static constexpr Field::Value kRefuse{0};
        static constexpr Field::Value kEmpty{2};

        IfThere if_there{};
        IfMissing if_missing{};

        [[nodiscard]] static Action of(std::span<const std::byte> bytes) noexcept;
        friend constexpr bool operator==(Action, Action) = default;
    };

    struct Wanted {
        DosAttr include{};
        DosAttr require{};

        [[nodiscard]] constexpr bool takes(DosAttr attr) const noexcept {
            return (attr != kDosAttrDirectory || include.has(kDosAttrDirectory))
                && require.within(attr);
        }
    };

    LongShareOp op{};
    LongPath path{};
    LongPath target{};
    ShareFileKey file{};
    ShareFindKey find{};
    std::optional<DosCursor> after{};
    std::optional<proto::FileSize> size{};
    DosStamp stamp{};
    Wanted wanted{};
    LongPattern::Over over{};
    Action action{};
    DosOpenMode mode{};

    [[nodiscard]] static LongShareRequest decode(
        LongShareOp op,
        std::span<const std::byte> payload
    );
};

}
