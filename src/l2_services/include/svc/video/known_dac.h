// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/video/display_id.h"
#include "svc/video/edid_maker_id.h"

namespace mister::svc::video {

enum class DacRange : std::uint8_t { Full, Limited, DacLimited };

[[nodiscard]] constexpr std::uint8_t wire_of(DacRange r) noexcept {
    return static_cast<std::uint8_t>(r);
}

[[nodiscard]] constexpr std::optional<DacRange> dac_range_of(unsigned raw) noexcept {
    switch (raw) {
        case static_cast<unsigned>(DacRange::Full):
            return DacRange::Full;
        case static_cast<unsigned>(DacRange::Limited):
            return DacRange::Limited;
        case static_cast<unsigned>(DacRange::DacLimited):
            return DacRange::DacLimited;
        default:
            return std::nullopt;
    }
}

struct KnownDac {
    static constexpr std::size_t kNameMax = 64;
    EdidMakerId maker{};
    DacRange range = DacRange::Full;
    bool audio_96k = false;
    std::optional<bool> composite_sync{};
    FixedStr<kNameMax, StrFit::Clip> name{};
    friend constexpr bool operator==(const KnownDac&, const KnownDac&) = default;
};

inline constexpr EdidMakerId kBuiltinFullRangeDac{0x48F4};
inline constexpr EdidMakerId kBuiltinLimitedRangeDac{0x04EF};

class KnownDacTable {
    TASTY_SEAT_RESIDENT(Main);

public:
    static constexpr std::size_t kMaxRows = 32;

    void append_file(std::string_view text) noexcept;

    void use_builtin_if_empty() noexcept;

    [[nodiscard]] std::optional<KnownDac> match(EdidMakerId maker) const noexcept;

    [[nodiscard]] std::size_t size() const noexcept {
        std::size_t held = 0;
        for (const std::optional<KnownDac>& row : rows_)
            if (row)
                ++held;
        return held;
    }

private:
    void take_line_(std::string_view line) noexcept;

    std::array<std::optional<KnownDac>, kMaxRows> rows_{};
};

}
