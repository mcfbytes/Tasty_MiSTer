// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <type_traits>

#include "app/hd/hd_osd_status.h"
#include "infra/json_out.h"
#include "infra/message_sum.h"
#include "infra/seat.h"
#include "infra/xthread/telemetry.h"

namespace mister::app::hd {

enum class HdRendererFault : std::uint8_t { RasterInit, Deadline, PortStuck, NeverReady };

enum class HdFailClass : std::uint8_t { None, DoesNotFit, Fatal };

struct HdFailRow {
    HdOsdStatus::Fail fail;
    HdFailClass sort;
    std::optional<HdRendererFault> fault;
};

inline constexpr auto kHdFailRows = std::to_array<HdFailRow>({
    {HdOsdStatus::Fail::None, HdFailClass::None, std::nullopt},
    {HdOsdStatus::Fail::NoSlotWindow, HdFailClass::DoesNotFit, std::nullopt},
    {HdOsdStatus::Fail::RasterInit, HdFailClass::Fatal, HdRendererFault::RasterInit},
    {HdOsdStatus::Fail::PortStuck, HdFailClass::Fatal, HdRendererFault::PortStuck},
    {HdOsdStatus::Fail::Deadline, HdFailClass::Fatal, HdRendererFault::Deadline},
});

consteval bool hd_fail_rows_are_indexed() {
    for (std::size_t i = 0; i < kHdFailRows.size(); ++i) {
        if (infra::ordinal(kHdFailRows[i].fail) != i)
            return false;
        if ((kHdFailRows[i].sort == HdFailClass::Fatal) != kHdFailRows[i].fault.has_value())
            return false;
    }
    return true;
}

static_assert(
    kHdFailRows.size() == infra::ordinal(HdOsdStatus::Fail::Deadline) + 1u,
    "kHdFailRows has one row per Fail; a Fail added past Deadline needs its row"
);
static_assert(
    hd_fail_rows_are_indexed(),
    "kHdFailRows is indexed by Fail, and exactly the Fatal rows name a fault"
);

[[nodiscard]] constexpr const HdFailRow& hd_fail_row(HdOsdStatus::Fail fail) noexcept {
    const std::size_t i = infra::ordinal(fail);
    return i < kHdFailRows.size() ? kHdFailRows[i] : kHdFailRows[0];
}

[[nodiscard]] constexpr std::optional<HdRendererFault> hd_renderer_fault(
    const HdOsdStatus& s
) noexcept {
    if (s.state != HdOsdStatus::State::Failed)
        return std::nullopt;
    return hd_fail_row(s.fail).fault;
}

[[nodiscard]] constexpr std::string_view hd_renderer_fault_name(HdRendererFault f) noexcept {
    switch (f) {
        case HdRendererFault::RasterInit:
            return "raster_init";
        case HdRendererFault::Deadline:
            return "deadline";
        case HdRendererFault::PortStuck:
            return "port_stuck";
        case HdRendererFault::NeverReady:
            return "never_ready";
    }
    return "unknown";
}

struct HdFatal {
    HdRendererFault cause = HdRendererFault::RasterInit;
};

static_assert(std::is_trivially_copyable_v<HdFatal>);

constexpr void to_json(infra::JsonOut& o, const HdFatal& f) noexcept {
    o.field("cause", f.cause);
}

using HdFatalCell = xthread::Telemetry<HdFatal, SeatTag::Ui>;

}
