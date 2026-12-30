// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <iterator>
#include <optional>
#include <span>
#include <type_traits>

#include "app/card_check.h"
#include "app/types.h"
#include "infra/fixed_str.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"
#include "os/child_process_exit.h"

namespace mister::app {

struct ScriptOutput {
    TASTY_SEAT_EXEMPT(component);
    static constexpr std::size_t kLines = 32;
    static constexpr std::size_t kLineMax = 120;

    using Line = FixedStr<kLineMax + 1, StrFit::Clip>;

    enum class State : std::uint8_t { Idle, Running, Stopping, Ended, Failed };

    State state = State::Idle;

    CorrelationTag run{};

    CorrelationTag refused{};

    std::optional<CardCheckStep> card{};

    infra::Tally total{};

    std::array<std::optional<Line>, kLines> lines{};

    os::ChildProcessExit exit = os::ChildProcessExit::failed();

    [[nodiscard]] std::span<const std::optional<Line>> held() const noexcept {
        const auto unheld = [](const std::optional<Line>& l) noexcept {
            return !l.has_value();
        };
        return {lines.begin(), std::ranges::find_if(lines, unheld)};
    }

    void keep(const Line& line) noexcept {
        const auto unheld = [](const std::optional<Line>& l) noexcept {
            return !l.has_value();
        };
        auto slot = std::ranges::find_if(lines, unheld);
        if (slot == lines.end()) {
            std::shift_left(lines.begin(), lines.end(), 1);
            slot = std::prev(lines.end());
        }
        *slot = line;
        total.add();
    }

    [[nodiscard]] constexpr bool live() const noexcept {
        return state == State::Running || state == State::Stopping;
    }

    [[nodiscard]] constexpr bool over() const noexcept {
        return state == State::Ended || state == State::Failed;
    }
};

static_assert(std::is_trivially_copyable_v<ScriptOutput>);

using ScriptOutputCell = xthread::Telemetry<ScriptOutput, SeatTag::Main>;

}
