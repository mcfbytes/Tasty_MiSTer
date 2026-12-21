// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "app/log_clock.h"
#include "app/types.h"
#include "infra/fixed_str.h"
#include "infra/json_out.h"
#include "infra/message_sum.h"
#include "infra/ordinal_rows.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"

namespace mister::app {

enum class ReplayLevel : std::uint8_t { Idle, AwaitPowerOn, Running, kCount };

struct ReplayLevelRow {
    ReplayLevel level;
    const char* name;
};

inline constexpr std::array<ReplayLevelRow, infra::ordinal(ReplayLevel::kCount)> kReplayLevelRows{{
    {ReplayLevel::Idle, "idle"},
    {ReplayLevel::AwaitPowerOn, "arming"},
    {ReplayLevel::Running, "running"},
}};
static_assert(
    infra::rows_are_ordinal(kReplayLevelRows, &ReplayLevelRow::level),
    "kReplayLevelRows: one row per ReplayLevel, each naming its own level"
);
inline constexpr auto kReplayLevelNames = infra::column(kReplayLevelRows, &ReplayLevelRow::name);
static_assert(infra::json_clean_names(kReplayLevelNames), "a name is rendered unescaped");

[[nodiscard]] constexpr const char* replay_level_name(ReplayLevel level) noexcept {
    const std::size_t i = infra::ordinal(level);
    return i < kReplayLevelRows.size() ? kReplayLevelRows[i].name : "?";
}

enum class ReplayEnd : std::uint8_t {
    None,
    Finished,
    Stopped,
    Superseded,
    CoreSwitch,
    RefLost,
    NoReference,
    EpochAmbiguous,
    Refused,
    kCount,
};

enum class ReplayRef : std::uint8_t { None, Counter, Vsync };

enum class EpochFail : std::uint8_t { None = 0, Retry = 1, Untimed = 2, Before = 3 };

struct ReplayStatus {
    ControlGeneration gen{};
    ReplayLevel level = ReplayLevel::Idle;
    ReplayEnd end = ReplayEnd::None;
    ReplayRef ref = ReplayRef::None;
    EpochFail epoch_fail = EpochFail::None;
    std::uint8_t pad_[2]{};
    infra::Niche<MoviePosition> movie_frame{};
    infra::Niche<MoviePosition> applied_frame{};
    infra::Tally writes{};
    infra::Tally on_time{};
    infra::Tally late{};
    infra::Tally pre_epoch{};
    infra::Tally underruns{};
    CoreFrameCount skipped_edges{};
    infra::Tally held_rounds{};
    infra::Tally pad_drops{};
    infra::Tally stale{};
    infra::Tally link_errors{};
    infra::Niche<MoviePosition> first_late_frame{};
    infra::Niche<MoviePosition> first_underrun_frame{};
    StatusMicros apply_min_us{};
    StatusMicros apply_max_us{};
    StatusMicros epoch_delay_us{};
    CoreFrameCount epoch_edge{};
    infra::Tally blk_late{};
    StatusMicros blk_late_max_us{};
    infra::Tally lost{};
    infra::Tally delayed{};
    StatusMicros gap_max_us{};
    infra::Niche<MoviePosition> gap_frame{};
    StatusMicros late_gap_us{};
    StatusMicros late_into_us{};
    StatusMicros late_edge_us{};
    infra::Tally late_depth{};
    std::int32_t depth_min = -1;
    infra::Niche<MoviePosition> depth_min_frame{};
    infra::Tally pad_held{};
    StatusMicros relay_lag_max_us{};
    infra::Tally relay_superseded{};
};

struct ReplayEndRow {
    ReplayEnd end;
    const char* name;
};

inline constexpr std::array<ReplayEndRow, infra::ordinal(ReplayEnd::kCount)> kReplayEndRows{{
    {ReplayEnd::None, "none"},
    {ReplayEnd::Finished, "finished"},
    {ReplayEnd::Stopped, "stopped"},
    {ReplayEnd::Superseded, "superseded"},
    {ReplayEnd::CoreSwitch, "switch"},
    {ReplayEnd::RefLost, "ref_lost"},
    {ReplayEnd::NoReference, "no_ref"},
    {ReplayEnd::EpochAmbiguous, "epoch"},
    {ReplayEnd::Refused, "refused"},
}};
static_assert(
    infra::rows_are_ordinal(kReplayEndRows, &ReplayEndRow::end),
    "kReplayEndRows: one row per ReplayEnd, each naming its own end"
);
inline constexpr auto kReplayEndNames = infra::column(kReplayEndRows, &ReplayEndRow::name);
static_assert(infra::json_clean_names(kReplayEndNames), "a name is rendered unescaped");

[[nodiscard]] constexpr const char* replay_end_name(ReplayEnd e) noexcept {
    const std::size_t i = infra::ordinal(e);
    return i < kReplayEndRows.size() ? kReplayEndRows[i].name : "?";
}

constexpr void to_json(infra::JsonOut& o, const ReplayStatus& s) noexcept {
    o.field("gen", s.gen);
    o.field("lvl", s.level);
    o.str("end", replay_end_name(s.end), infra::json_longest(kReplayEndNames));
    o.field("ref", s.ref);
    o.field("frame", s.movie_frame.value_or(kNoMovieFrame));
    o.field("applied", s.applied_frame.value_or(kNoMovieFrame));
    o.field("writes", s.writes);
    o.field("on_time", s.on_time);
    o.field("late", s.late);
    o.field("first_late", s.first_late_frame.value_or(kNoMovieFrame));
    o.field("underruns", s.underruns);
    o.field("first_underrun", s.first_underrun_frame.value_or(kNoMovieFrame));
    o.field("pre_epoch", s.pre_epoch);
    o.field("skipped", s.skipped_edges);
    o.field("held", s.held_rounds);
    o.field("drops", s.pad_drops);
    o.field("stale", s.stale);
    o.field("link_err", s.link_errors);
    o.field("min_us", s.apply_min_us.count());
    o.field("max_us", s.apply_max_us.count());
    o.field("epoch_us", s.epoch_delay_us.count());
    o.field("epoch", s.epoch_edge);
    o.field("blk_late", s.blk_late);
    o.field("blk_max_us", s.blk_late_max_us.count());
    o.field("lost", s.lost);
    o.field("delayed", s.delayed);
    o.field("gap_max_us", s.gap_max_us.count());
    o.field("gap_frame", s.gap_frame.value_or(kNoMovieFrame));
    o.field("late_gap_us", s.late_gap_us.count());
    o.field("late_into_us", s.late_into_us.count());
    o.field("late_edge_us", s.late_edge_us.count());
    o.field("late_depth", s.late_depth);
    o.field("depth_min", s.depth_min);
    o.field("depth_min_frame", s.depth_min_frame.value_or(kNoMovieFrame));
    o.field("pad_held", s.pad_held);
    o.field("relay_max_us", s.relay_lag_max_us.count());
    o.field("relay_sup", s.relay_superseded);
}

using ReplayStatusCell = xthread::Telemetry<ReplayStatus, SeatTag::RT>;

using ReplayStatusText = FixedStr<832, StrFit::Clip>;
static_assert(
    infra::json_worst_len<ReplayStatus>() <= ReplayStatusText::kCapacity,
    "the status text never clips"
);
[[nodiscard]] ReplayStatusText format_replay_status(const ReplayStatus& s) noexcept;

[[nodiscard]] const char* replay_end_sentence(
    ReplayEnd e,
    EpochFail fail = EpochFail::None
) noexcept;

}
