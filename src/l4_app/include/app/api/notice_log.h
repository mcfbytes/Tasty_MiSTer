// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/api/api_notice.h"
#include "app/api/notice_seq.h"
#include "infra/fixed_ring.h"
#include "infra/seat.h"
#include "infra/tally.h"

namespace mister::app::api {

class NoticeLog {
    TASTY_SEAT_RESIDENT(Api);

public:
    struct Entry {
        NoticeSeq seq{};
        ApiNotice notice{};
    };

    struct Next {
        Entry entry{};
        infra::Tally lost{};
    };

    void add(const ApiNotice& notice) noexcept;

    void skip(infra::Tally lost) noexcept { newest_ = newest_.past(lost); }

    [[nodiscard]] NoticeSeq newest() const noexcept { return newest_; }

    [[nodiscard]] const Entry& last() const noexcept { return last_; }

    [[nodiscard]] std::optional<Next> after(NoticeSeq told) const noexcept;

private:
    infra::FixedRing<Entry, kNoticeDepth> entries_{};
    NoticeSeq newest_{};
    Entry last_{};
};

}
