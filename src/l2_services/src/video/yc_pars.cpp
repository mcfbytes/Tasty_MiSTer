// SPDX-License-Identifier: GPL-3.0-or-later
#include "svc/video/yc_pars.h"

#include <cmath>
#include <limits>

#include "hal/link_words.h"
#include "hal/reg_field.h"
#include "svc/video/video_sample.h"

namespace mister::svc::video {

namespace {

struct Fraction {
    std::uint64_t num = 0;
    std::uint64_t den = 1;

    [[nodiscard]] constexpr Fraction times(std::uint64_t n) const noexcept {
        return Fraction{.num = num * n, .den = den};
    }

    [[nodiscard]] constexpr std::uint64_t rounded() const noexcept {
        return (num + (den >> 1)) / den;
    }
};

constexpr std::size_t kPhaseWords = 3;
constexpr std::size_t kBurstWords = 2;
static_assert(1 + kPhaseWords + kBurstWords + 1 == kYcWords);

struct PhaseStep {
    std::uint64_t v = 0;

    static constexpr hal::RegField<std::uint64_t> kAccumulator{.lsb = 0, .mask = 0xFF'FFFF'FFFF};

    [[nodiscard]] static constexpr PhaseStep of_turns(Fraction turns) noexcept {
        return PhaseStep{kAccumulator.get(turns.times(kAccumulator.mask + 1).rounded())};
    }

    [[nodiscard]] static PhaseStep of_turns(double turns) noexcept {
        const double scaled = turns * (static_cast<double>(kAccumulator.mask) + 1.0);
        if (!(scaled >= 0.0) || scaled >= kInt64Limit)
            return PhaseStep{};
        return PhaseStep{kAccumulator.get(static_cast<std::uint64_t>(scaled))};
    }

    [[nodiscard]] constexpr hal::LinkWords<kPhaseWords> words() const noexcept {
        return hal::LinkWords<kPhaseWords>::le(v);
    }

private:
    static constexpr double kInt64Limit = static_cast<double>(
        std::numeric_limits<std::int64_t>::max()
    );
};

constexpr float kTimerHzF = 100'000'000.f;
constexpr float kPalBelowFps = 55.f;

constexpr float kClockScale = 100.f;
constexpr double kClockScaleD = static_cast<double>(kClockScale);

constexpr std::uint32_t kFieldsPerFrame = 2;

[[nodiscard]] FabricTicks frame_ticks(const VideoSample& s) noexcept {
    return s.interlaced() ? s.vtime * kFieldsPerFrame : s.vtime;
}

struct Subcarrier {
    float mhz = 0.0f;
    Fraction cycles_per_tick{};

    [[nodiscard]] PhaseStep frame_locked(const VideoSample& s) const noexcept {
        const FabricTicks ticks = frame_ticks(s);
        if (ticks == FabricTicks::zero() || s.frame_clocks == 0)
            return PhaseStep{};
        const std::uint64_t cycles = cycles_per_tick.times(ticks.count()).rounded();
        return PhaseStep::of_turns(Fraction{.num = cycles % s.frame_clocks, .den = s.frame_clocks});
    }
};

constexpr Subcarrier kPal{
    .mhz = 4.43361875f,
    .cycles_per_tick = {.num = 17734475, .den = 400'000'000}
};
constexpr Subcarrier kPalM{
    .mhz = 3.575611f,
    .cycles_per_tick = {.num = 3575611, .den = 100'000'000}
};
constexpr Subcarrier kNtsc{
    .mhz = 3.579545f,
    .cycles_per_tick = {.num = 315'000'000, .den = 8'800'000'000}
};

constexpr Fraction kTwelfthTurn{.num = 1, .den = 12};
constexpr double kExactRatio = static_cast<double>(kTwelfthTurn.den);
constexpr double kExactRatioTolerance = 0.001;

struct BurstRange {
    std::uint64_t v = 0;

    [[nodiscard]] static BurstRange of_cycles(double cycles) noexcept {
        const std::uint64_t start = edge(kStartCycles * cycles);
        const std::uint64_t end = edge(kCycles * cycles) + start;
        return BurstRange{kStart.set({}, {start}) | end};
    }

    [[nodiscard]] constexpr hal::LinkWords<kBurstWords> words() const noexcept {
        return hal::LinkWords<kBurstWords>::le(v);
    }

private:
    static constexpr double kStartCycles = static_cast<double>(3.7f);
    static constexpr double kCycles = static_cast<double>(9.0f);
    static constexpr hal::RegField<std::uint64_t> kStart{
        .lsb = 10,
        .mask = std::numeric_limits<std::uint64_t>::max() >> 10
    };
    static constexpr double kLimit = static_cast<double>(std::numeric_limits<std::int32_t>::max());

    [[nodiscard]] static std::uint64_t edge(double clocks) noexcept {
        if (!(clocks >= 0.0) || clocks >= kLimit)
            return 0;
        return static_cast<std::uint64_t>(clocks);
    }
};

constexpr hal::LinkWord kYcEnable{0x1};
constexpr hal::LinkWord kYcCvbs{0x2};
constexpr hal::LinkWord kYcPal{0x4};
constexpr hal::LinkWord kSubcarrierOn{0x1};

}

YcPars yc_pars(const VideoSample& s, YcOutput out, NtscMode mode) noexcept {
    if (out == YcOutput::Off)
        return YcPars{};

    const float fps = s.vtime != FabricTicks::zero()
        ? kTimerHzF / static_cast<float>(s.vtime.count())
        : 0.f;
    const bool pal = fps < kPalBelowFps;
    const Subcarrier& sc = (pal || mode == NtscMode::Pal60) ? kPal
        : mode == NtscMode::PalM                            ? kPalM
                                                            : kNtsc;
    const double clk_ref = static_cast<double>(sc.mhz);

    double clk_video = 0.0;
    PhaseStep phase{};
    if (s.frame_clocks != 0) {
        clk_video = s.frame_clocks * kClockScaleD / frame_ticks(s).count();
        const bool exact = !s.interlaced()
            && !pal
            && mode == NtscMode::Ntsc
            && std::fabs(clk_video / clk_ref - kExactRatio) < kExactRatioTolerance;
        phase = exact ? PhaseStep::of_turns(kTwelfthTurn) : sc.frame_locked(s);
    } else {
        clk_video = static_cast<double>(
            static_cast<float>(s.ctime) * kClockScale / static_cast<float>(s.ptime)
        );
        phase = PhaseStep::of_turns(clk_ref / clk_video);
    }
    const BurstRange burst = BurstRange::of_cycles(clk_video / clk_ref);

    hal::LinkWord config = (pal || mode != NtscMode::Ntsc) ? kYcPal : hal::LinkWord{};
    if (out == YcOutput::Composite)
        config = config.with(kYcCvbs).with(kYcEnable);
    if (out == YcOutput::SVideo)
        config = config.with(kYcEnable);
    const hal::LinkWord subcarrier = out == YcOutput::SubcarrierOnly ? kSubcarrierOn
                                                                     : hal::LinkWord{};

    std::array<hal::LinkWord, kYcWords> words{};
    std::size_t n = 0;
    const auto put = [&words, &n](hal::LinkWord w) noexcept {
        words[n] = w;
        ++n;
    };
    put(config);
    for (const hal::LinkWord w : phase.words().words)
        put(w);
    for (const hal::LinkWord w : burst.words().words)
        put(w);
    put(subcarrier);
    return YcPars{.words = words};
}

}
