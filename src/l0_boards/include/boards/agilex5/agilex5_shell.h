// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "boards/agilex5/agilex5_shell_map.h"
#include "hal/block_view.h"
#include "hal/lw_map_generation.h"
#include "hal/ref_clock_hz.h"
#include "hal/reg_access.h"
#include "hal/reg_word.h"
#include "hal/types.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "os/delay.h"

namespace mister::boards::agilex5 {

struct ShellPage {
    enum class Reg : std::uint32_t {};
    static constexpr std::size_t kSize = 0x1000;
    static constexpr hal::RegAccess kAccess = hal::RegAccess::ReadWrite;

    [[nodiscard]] static constexpr Reg at(hal::LwOffset in_page) noexcept { return Reg{in_page.v}; }
};

inline constexpr hal::LwOffset kShellBase{0x1'0000u};
inline constexpr hal::LwOffset kMagicAt{0x000u};
inline constexpr hal::LwOffset kGenAt{0x004u};

struct ShellWords {
    static constexpr hal::RegWord kMagic{0x4135'5348u};
    static constexpr hal::RegWord kPairMagicHigh{0x5CA6'2300u};
    static constexpr hal::RegWord kPairMagicMask{0xFFFF'FF00u};
    static constexpr hal::RegWord kStatDdrIdle{1u << 1};
    static constexpr hal::RegWord kStatReleased{1u << 2};
    static constexpr hal::RegWord kStatCramReady{1u << 3};
    static constexpr hal::RegWord kStatCramFail{1u << 4};
    static constexpr hal::RegWord kRun{1u};
    static constexpr hal::RegWord kStop{0u};
    static constexpr hal::RegWord kRelease{1u};
    static constexpr hal::RegWord kCapCoreRam{1u << 5};
    static constexpr hal::RegWord kCapHdmi{1u << 2};
    static constexpr hal::RegWord kCapPclk{1u << 7};
    static constexpr hal::RegWord kPairOvf{1u};
    static constexpr hal::RegField<std::uint32_t> kGen{.lsb = 16, .mask = 0xFFFFu};
    static constexpr hal::RegField<std::uint32_t> kOvfCount{.lsb = 16, .mask = 0xFFFFu};

    [[nodiscard]] static constexpr std::optional<hal::LwMapGeneration> map_generation(
        hal::RegWord gen
    ) noexcept {
        return gen.decoded([](std::uint32_t w) { return hal::LwMapGeneration::of(kGen.get(w)); });
    }

    [[nodiscard]] static constexpr bool pair_magic_ok(hal::RegWord w) noexcept {
        return w.masked(kPairMagicMask) == kPairMagicHigh;
    }

    [[nodiscard]] static constexpr infra::Tally ovf_count(hal::RegWord w) noexcept {
        return w.decoded([](std::uint32_t r) { return infra::Tally{kOvfCount.get(r)}; });
    }
};

struct ShellBounds {
    static constexpr std::chrono::microseconds kMeasureInterval{10'000};
    static constexpr hal::Permille kRateTolerance{20};
    static constexpr std::chrono::microseconds kReleaseBound{100'000};
    static constexpr std::chrono::microseconds kDdrIdleBound{5'000};
    static constexpr std::chrono::microseconds kPoll{250};
    static constexpr std::chrono::milliseconds kCalibrationBound{8'000};
};

enum class CramState : std::uint8_t { Pending, Ready, Failed };

class ShellPort {
    TASTY_SEAT_RESIDENT(Main);

public:
    ShellPort(hal::BlockView<ShellPage> page, ShellMap map) noexcept : page_(page), map_(map) {}

    [[nodiscard]] static hal::RegWord magic(hal::BlockView<ShellPage> page) noexcept;
    [[nodiscard]] static hal::RegWord gen(hal::BlockView<ShellPage> page) noexcept;

    [[nodiscard]] const ShellMap& map() const noexcept { return map_; }

    [[nodiscard]] hal::RegWord caps() const noexcept;
    [[nodiscard]] hal::RegWord pair_magic() const noexcept;
    [[nodiscard]] hal::RegWord pair_stat() const noexcept;
    [[nodiscard]] hal::RegWord ticks() const noexcept;

    [[nodiscard]] CramState cram() const noexcept;

    [[nodiscard]] Ex<void> measure(
        hal::RefClockHz refclk,
        const os::IClock& clock,
        os::IDelay& delay
    ) const noexcept;

    [[nodiscard]] Ex<void> release(os::IDelay& delay) const noexcept;
    void run() const noexcept;

    [[nodiscard]] Ex<void> stop_ddr(os::IDelay& delay) const noexcept;

private:
    [[nodiscard]] bool stat_has_(hal::RegWord bit) const noexcept;
    [[nodiscard]] Ex<void> await_(
        hal::RegWord bit,
        std::chrono::microseconds bound,
        os::IDelay& delay
    ) const noexcept;

    hal::BlockView<ShellPage> page_;
    ShellMap map_;
};

[[nodiscard]] Ex<ShellPort> probe_shell(
    hal::BlockView<ShellPage> page,
    std::span<const ShellMap> maps,
    hal::LwMapGeneration expected
) noexcept;

}
