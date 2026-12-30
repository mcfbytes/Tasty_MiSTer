// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <span>

#include "cores/n64/n64_options.h"
#include "proto/bit_field.h"
#include "proto/status_word.h"
#include "proto/types.h"
#include "svc/input/stick_index.h"
#include "svc/input/stick_place.h"
#include "svc/input/stick_routing.h"
#include "svc/types.h"

namespace mister::cores::n64 {

namespace detail {

struct StickMove {
    svc::input::StickPlace from;
    svc::input::StickPlace to;
};

[[nodiscard]] consteval svc::input::StickPlace left_of(svc::PlayerIndex player) noexcept {
    return {.player = player, .stick = svc::input::kLeftStick};
}

[[nodiscard]] consteval svc::input::StickPlace right_of(svc::PlayerIndex player) noexcept {
    return {.player = player, .stick = svc::input::kRightStick};
}

inline constexpr svc::PlayerIndex kPad1{0};
inline constexpr svc::PlayerIndex kPad2{1};
inline constexpr svc::PlayerIndex kPad3{2};
inline constexpr svc::PlayerIndex kPad4{3};
inline constexpr svc::PlayerIndex kPad5{4};
inline constexpr svc::PlayerIndex kPad6{5};

inline constexpr auto kToThirdPad = std::to_array<StickMove>({
    {.from = right_of(kPad1), .to = left_of(kPad3)},
    {.from = right_of(kPad2), .to = left_of(kPad4)},
    {.from = left_of(kPad4), .to = right_of(kPad2)},
    {.from = left_of(kPad5), .to = right_of(kPad3)},
});

inline constexpr auto kToSecondPad = std::to_array<StickMove>({
    {.from = right_of(kPad1), .to = left_of(kPad2)},
    {.from = right_of(kPad3), .to = left_of(kPad4)},
    {.from = left_of(kPad2), .to = right_of(kPad1)},
    {.from = left_of(kPad4), .to = right_of(kPad3)},
    {.from = left_of(kPad6), .to = right_of(kPad5)},
});

}

class StickSwap final : public svc::input::IStickRouting {
public:
    [[nodiscard]] svc::input::StickPlace route(
        svc::input::StickPlace from,
        const proto::StatusWord& options
    ) const noexcept override {
        svc::input::StickPlace at = from;
        if (on_(options, opt::kStickSwap))
            at.stick = other_(at.stick);
        if (on_(options, opt::kDualThird))
            at = moved_(at, detail::kToThirdPad);
        if (on_(options, opt::kDualSecond))
            at = moved_(at, detail::kToSecondPad);
        return at;
    }

private:
    [[nodiscard]] static constexpr bool on_(
        const proto::StatusWord& options,
        proto::BitField option
    ) noexcept {
        return options.field(option) != proto::FieldValue{};
    }

    [[nodiscard]] static constexpr svc::input::StickIndex other_(
        svc::input::StickIndex stick
    ) noexcept {
        return stick == svc::input::kLeftStick ? svc::input::kRightStick : svc::input::kLeftStick;
    }

    [[nodiscard]] static constexpr svc::input::StickPlace moved_(
        svc::input::StickPlace at,
        std::span<const detail::StickMove> moves
    ) noexcept {
        for (const detail::StickMove& move : moves)
            if (move.from == at)
                return move.to;
        return at;
    }
};

inline constexpr StickSwap kStickSwap{};

}
