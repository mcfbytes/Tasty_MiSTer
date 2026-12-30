// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>

#include "hal/block_view.h"
#include "hal/proven_lw.h"
#include "hal/rate_method.h"
#include "hal/reg_access.h"
#include "hal/reg_field.h"
#include "hal/reg_word.h"
#include "hal/types.h"
#include "infra/seat.h"

namespace mister::boards::agilex5 {

struct PclkLayout {
    enum class Reg : std::uint32_t {
        Magic = 0x00,
        Info = 0x04,
        Status = 0x10,
        GenCtl = 0x44,
        GenCount = 0x74,
    };
    static constexpr std::size_t kSize = 0x80;
    static constexpr hal::RegAccess kAccess = hal::RegAccess::ReadWrite;

    static constexpr hal::RegWord kMagic{0x5043'4C4Bu};
    static constexpr hal::RegWord kInfoGenlock{1u << 17};
    static constexpr hal::RegWord kStatusAsked{1u << 4};
    static constexpr hal::RegWord kStatusFallback{1u << 5};
    static constexpr hal::RegWord kStatusClockLocked{1u << 8};
    static constexpr hal::RegWord kStatusGenLocked{1u << 13};
    static constexpr hal::RegField<std::uint32_t> kWay{.lsb = 11, .mask = 0x3u};
    static constexpr hal::RegField<std::uint32_t> kWhy{.lsb = 19, .mask = 0xFu};

    [[nodiscard]] static constexpr hal::RegWord control(hal::RateMethod method) noexcept {
        switch (method) {
            case hal::RateMethod::Auto:
                return hal::RegWord{0u};
            case hal::RateMethod::Clock:
                return hal::RegWord{1u};
            case hal::RateMethod::Genlock:
                return hal::RegWord{2u};
        }
        return hal::RegWord{0u};
    }

    [[nodiscard]] static constexpr hal::RateFacts facts(hal::RegWord status) noexcept {
        hal::RateFacts out{.offered = true, .asked = status.intersects(kStatusAsked)};
        const std::uint32_t way = status.decoded([](std::uint32_t b) { return kWay.get(b); });
        const std::uint32_t why = status.decoded([](std::uint32_t b) { return kWhy.get(b); });
        if (way == 1u) {
            out.way = hal::RateWay::Clock;
            out.locked = status.intersects(kStatusClockLocked);
        } else if (way == 2u) {
            out.way = hal::RateWay::Genlock;
            out.locked = status.intersects(kStatusGenLocked);
        }
        switch (why) {
            case 0u:
                if (status.intersects(kStatusFallback))
                    out.why = hal::RateRefusal::NoClockChip;
                break;
            case 1u:
                out.why = hal::RateRefusal::VrrOn;
                break;
            case 2u:
                out.why = hal::RateRefusal::Mode;
                break;
            case 3u:
                out.why = hal::RateRefusal::FrontPorch;
                break;
            case 4u:
                out.why = hal::RateRefusal::CoreRate;
                break;
            default:
                out.why = hal::RateRefusal::Unknown;
                break;
        }
        return out;
    }
};

inline constexpr hal::LwOffset kPclkBase{0x1'3000u};

class PclkPage {
    TASTY_SEAT_RESIDENT(Main);

public:
    [[nodiscard]] static std::optional<PclkPage> over(hal::ProvenLw lw) noexcept;

    [[nodiscard]] bool owes(hal::RateMethod method) const noexcept { return stored_ != method; }

    void choose(hal::RateMethod method) noexcept;
    [[nodiscard]] hal::RegWord status() const noexcept;

    [[nodiscard]] hal::RegWord gen_count() const noexcept;

private:
    PclkPage(hal::ProvenLw lw, hal::BlockView<PclkLayout> view) noexcept
        : lw_(std::move(lw)),
          view_(view) {}

    hal::ProvenLw lw_;
    hal::BlockView<PclkLayout> view_;
    std::optional<hal::RateMethod> stored_{};
};

}
