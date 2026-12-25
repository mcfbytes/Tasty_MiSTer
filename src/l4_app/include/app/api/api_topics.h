// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "app/api/api_method.h"
#include "app/api/api_notice.h"
#include "app/api/api_session.h"
#include "app/api/notice_log.h"
#include "app/slot_occupancy.h"
#include "app/ui_page_kind.h"
#include "app/ui_page_record.h"
#include "infra/json_line_out.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/rt_stats.h"
#include "reactor/round_timing.h"

namespace mister::app::api {

class ApiTopics {
    TASTY_SEAT_RESIDENT(Api);

public:
    struct Sources {
        const ApiSessionCell& session;
        const SlotOccupancyCell& slots;
        const UiPageCell& menu;
        const reactor::RoundTimingCell& timing;
        const xthread::RtStats& stats;
        ApiNoticeLane& notices;
    };

    explicit ApiTopics(const Sources& from) noexcept;

    [[nodiscard]] ApiTopicSet refresh() noexcept;

    void write(infra::JsonLineOut& out, ApiTopic topic) const noexcept;
    void write_notice(infra::JsonLineOut& out, const NoticeLog::Next& next) const noexcept;

    [[nodiscard]] const NoticeLog& notices() const noexcept { return log_; }

    [[nodiscard]] bool notices_pending() const noexcept { return lane_.size() != 0; }

private:
    struct Menu {
        UiPageKind page = UiPageKind::None;
        UiKeyOwner keys = UiKeyOwner::Menu;
        infra::Tally depth{};
        friend constexpr bool operator==(const Menu&, const Menu&) noexcept = default;
    };

    [[nodiscard]] bool take_menu_() noexcept;
    void take_notices_() noexcept;
    void moved_(ApiTopicSet& set, ApiTopic topic) noexcept;

    void write_core_(infra::JsonLineOut& out) const noexcept;
    void write_media_(infra::JsonLineOut& out) const noexcept;
    void write_menu_(infra::JsonLineOut& out) const noexcept;
    void write_timing_(infra::JsonLineOut& out) const noexcept;

    Sources from_;
    ApiNoticeLane::Consumer lane_;
    infra::Tally lane_losses_{};
    NoticeLog log_{};

    ApiSessionCell::Reader session_reader_{};
    SlotOccupancyCell::Reader slots_reader_{};
    UiPageCell::Reader menu_reader_{};
    reactor::RoundTimingCell::Reader timing_reader_{};
    ApiSession session_{};
    SlotOccupancy slots_{.conf_gen = proto::BindGeneration{1}};
    Menu menu_{};
    reactor::RoundTiming timing_{};
    infra::Tally vsync_timeouts_{};
    std::array<infra::Tally, infra::ordinal(ApiTopic::kCount)> revs_{};
};

}
