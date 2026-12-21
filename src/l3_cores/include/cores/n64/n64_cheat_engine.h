// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "cores/cheat_sink.h"
#include "cores/core_window.h"
#include "cores/n64/n64_cheat_code.h"
#include "cores/n64/n64_db_tags.h"
#include "infra/error.h"
#include "infra/niche.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/prelude.h"
#include "os/clock.h"
#include "os/deadline.h"
#include "cores/n64/n64_ntsc_cadence.h"

namespace mister::cores::n64 {

enum class CheatTick : std::uint8_t {
    Idle,
    Ran,
    Invalid,
};

struct CheatGates {
    bool loaded = false;
    SystemType system = SystemType::Ntsc;
    bool enabled = false;
    bool gs_pressed = false;
};

class CheatEngine final : public ICheatSink {
    TASTY_SEAT_RESIDENT(RT);

public:
    CheatEngine(const os::IClock& clock, infra::OptRef<ICoreWindow> window) noexcept
        : clock_(clock),
          window_(window) {}

    static constexpr std::chrono::milliseconds kNoGameGap{1000};

    static constexpr std::chrono::milliseconds kResetGap{2500};

    static constexpr std::chrono::milliseconds kMaxLag{100};

    [[nodiscard]] Ex<void> apply(
        std::span<const std::uint8_t> table,
        CheatUnit unit,
        proto::link::CheatFeed& feed
    ) override;

    [[nodiscard]] CheatTick tick(const CheatGates& gates) noexcept;

    void rearm_boot_codes() noexcept;

    [[nodiscard]] std::uint32_t count() const noexcept;
    [[nodiscard]] infra::Tally applies() const noexcept;
    [[nodiscard]] infra::Tally passes() const noexcept;
    [[nodiscard]] infra::Tally code_writes() const noexcept;
    [[nodiscard]] infra::Tally invalids() const noexcept;
    [[nodiscard]] infra::Tally window_refusals() const noexcept;
    [[nodiscard]] infra::Tally wire_faults() const noexcept;
    [[nodiscard]] infra::Tally dropped_records() const noexcept;

private:
    enum class CodeOutcome : std::uint8_t { Done, Unfulfilled, Invalid };

    [[nodiscard]] CodeOutcome execute_(CheatCode& c, bool gs_pressed) noexcept;

    [[nodiscard]] static CodeOutcome compare_(
        std::span<const std::uint8_t> mem,
        const CheatCode& c
    ) noexcept;
    [[nodiscard]] bool write_back_(const CheatCode& c) noexcept;

    const os::IClock& clock_;
    infra::OptRef<ICoreWindow> window_;
    std::array<CheatCode, CheatCode::kMax> codes_{};
    std::uint32_t count_ = 0;

    infra::Niche<os::Deadline> due_{};
    NtscCadence cadence_{};
    infra::Tally applies_{};
    infra::Tally passes_{};
    infra::Tally code_writes_{};
    infra::Tally invalids_{};
    infra::Tally window_refusals_{};
    infra::Tally wire_faults_{};
    infra::Tally dropped_records_{};
};

}
