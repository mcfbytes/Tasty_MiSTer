// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <span>
#include <string_view>

#include "app/baud_table.h"
#include "cores/types.h"
#include "infra/fixed_str.h"

namespace mister::app {

class BaudMenu {
public:
    static constexpr std::size_t kLabelChars = 16;
    using Label = FixedStr<kLabelChars + 1, StrFit::Clip>;

    struct Choice {
        cores::BaudRate speed{};
        Label label{};
    };

    constexpr BaudMenu() noexcept = default;

    [[nodiscard]] static BaudMenu of(const BaudTable& table, std::string_view token) noexcept;

    [[nodiscard]] static constexpr BaudMenu mlink() noexcept {
        constexpr cores::BaudRate kMidiSpeed{31250};
        BaudMenu out{};
        for (std::size_t i = 0; i < kMlinkSpeeds.size(); ++i) {
            Choice& c = out.choices_[i];
            c.speed = kMlinkSpeeds[i];
            (void)c.label.assign(c.speed.text().view());
            if (c.speed == kMidiSpeed)
                (void)c.label.append("/MIDI");
        }
        return out;
    }

    [[nodiscard]] constexpr std::span<const Choice> offered() const noexcept {
        const auto end = std::ranges::find(choices_, cores::BaudRate{}, &Choice::speed);
        return {choices_.begin(), end};
    }

private:
    std::array<Choice, BaudTable{}.speed.size()> choices_{};
};

inline constexpr BaudMenu kMlinkMenu = BaudMenu::mlink();

}
