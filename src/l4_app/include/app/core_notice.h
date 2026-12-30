// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <type_traits>

#include "cores/load_notice.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"
#include "proto/types.h"

namespace mister::app {

struct CoreNotice {
    FixedStr<512, StrFit::Clip> text{};
    cores::NoticeHold hold = cores::NoticeHold::Info;
    proto::BindGeneration gen{};
    cores::NoticeOver over = cores::NoticeOver::Core;

    [[nodiscard]] static std::optional<CoreNotice> of(
        cores::LoadNotice notice,
        proto::BindGeneration gen
    ) noexcept {
        if (notice.text.empty())
            return std::nullopt;
        CoreNotice out{.hold = notice.hold, .gen = gen};
        (void)out.text.assign(notice.text);
        return out;
    }
};

static_assert(std::is_trivially_copyable_v<CoreNotice>);
using CoreNoticeCell = xthread::Telemetry<CoreNotice, SeatTag::Main>;

struct ServantNoticeRecord {
    cores::ServantNotice notice = cores::ServantNotice::None;
    infra::Tally count{};
};

static_assert(std::is_trivially_copyable_v<ServantNoticeRecord>);
using DiskNoticeCell = xthread::Telemetry<ServantNoticeRecord, SeatTag::Io>;
using CartNoticeCell = xthread::Telemetry<ServantNoticeRecord, SeatTag::Pcm>;

using TapeCell = xthread::Telemetry<std::optional<cores::TapeProgress>, SeatTag::Pcm>;

}
