// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

#include "app/capture/frame_stamp.h"
#include "app/lat_stat.h"
#include "app/capture/rec_control.h"
#include "app/types.h"
#include "infra/fixed_str.h"
#include "infra/json_out.h"
#include "infra/message_sum.h"
#include "infra/ordinal_rows.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"

namespace mister::app::capture {

enum class RecState : std::uint8_t { Idle, Probing, Armed, Recording, Closing };

struct RecStateRow {
    RecState state;
    const char* name;
};

inline constexpr std::array<RecStateRow, infra::ordinal(RecState::Closing) + 1> kRecStateRows{{
    {RecState::Idle, "idle"},
    {RecState::Probing, "probing"},
    {RecState::Armed, "armed"},
    {RecState::Recording, "recording"},
    {RecState::Closing, "closing"},
}};
static_assert(
    infra::rows_are_ordinal<infra::ordinal(RecState::Closing) + 1>(
        kRecStateRows,
        &RecStateRow::state
    ),
    "kRecStateRows: one row per RecState, each naming its own state"
);
inline constexpr auto kRecStateNames = infra::column(kRecStateRows, &RecStateRow::name);
static_assert(infra::json_clean_names(kRecStateNames), "a name is rendered unescaped");

[[nodiscard]] constexpr const char* rec_state_name(RecState s) noexcept {
    const std::size_t i = infra::ordinal(s);
    return i < kRecStateRows.size() ? kRecStateRows[i].name : "?";
}

[[nodiscard]] const char* rec_verdict_name(RecVerdict v) noexcept;

[[nodiscard]] const char* rec_verdict_remedy(RecVerdict v) noexcept;

struct RecorderStatus {
    ControlGeneration gen{};
    RecState state = RecState::Idle;
    RecVerdict end = RecVerdict::None;
    std::uint8_t stride_mib = 0;
    bool lowlat = false;
    bool anchored = false;
    bool avi = false;
    bool interlaced = false;
    std::uint8_t depth = 0;
    std::uint16_t width = 0;
    std::uint16_t height = 0;
    CoreFrameCount rows{};
    infra::Tally captured{};
    CoreFrameCount missed{};
    infra::Tally torn{};
    infra::Tally backpressure{};
    infra::Tally resize{};
    infra::Tally gap_estimated{};
    infra::Tally stamp_drift{};
    infra::Tally rebased{};
    infra::Tally bad_header{};
    infra::Tally woven{};
    infra::Tally unmatched{};
    LatStat copy_us{};
    std::uint32_t arena_kib = 0;
    WideCoreFrame first_core_frame{};
    WideCoreFrame last_core_frame{};
};

constexpr void to_json(infra::JsonOut& o, const RecorderStatus& s) noexcept {
    o.str("state", rec_state_name(s.state), infra::json_longest(kRecStateNames));
    o.field("gen", s.gen);
    o.field("avi", s.avi);
    o.field("stride_mib", s.stride_mib);
    o.field("lowlat", s.lowlat);
    o.field("anchored", s.anchored);
    o.field("interlaced", s.interlaced);
    o.field("w", s.width);
    o.field("h", s.height);
    o.field("rows", s.rows);
    o.field("captured", s.captured);
    o.field("missed", s.missed);
    o.field("torn", s.torn);
    o.field("backpressure", s.backpressure);
    o.field("resize", s.resize);
    o.field("gaps", s.gap_estimated);
    o.field("drift", s.stamp_drift);
    o.field("rebased", s.rebased);
    o.field("bad_header", s.bad_header);
    o.field("woven", s.woven);
    o.field("unmatched", s.unmatched);
    o.field("copy_us", s.copy_us.last.count());
    o.field("copy_us_max", s.copy_us.max.count());
    o.field("arena_kib", s.arena_kib);
    o.field("depth", s.depth);
    o.field("first", s.first_core_frame);
    o.field("last", s.last_core_frame);
}

using RecorderStatusCell = xthread::Telemetry<RecorderStatus, SeatTag::Capture>;

using RecStatusText = FixedStr<640, StrFit::Clip>;

static_assert(
    infra::json_worst_len<RecorderStatus>() <= RecStatusText::kCapacity,
    "the status text never clips"
);
[[nodiscard]] RecStatusText format_recorder_status(const RecorderStatus& s) noexcept;

}
