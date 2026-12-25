// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/api/notice_log.h"

namespace mister::app::api {

void NoticeLog::add(const ApiNotice& notice) noexcept {
    newest_ = newest_.next();
    last_ = Entry{newest_, notice};
    entries_.push_newest(last_);
}

std::optional<NoticeLog::Next> NoticeLog::after(NoticeSeq told) const noexcept {

    const auto next = entries_.oldest_where([told](const Entry& e) { return e.seq > told; });
    if (!next)
        return std::nullopt;
    return Next{.entry = *next, .lost = next->seq.missed_since(told)};
}

}
