// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/recent_edits.h"

#include <algorithm>

namespace mister::ui {

void RecentEdits::note(const Entry& edit) noexcept {
    TASTY_SEAT_BODY(RecentEdits);
    Entry first = edit;
    RowIndex at = row_after(count_);
    for (const RowIndex i : rows(count_)) {
        if (held_[i].made.id != edit.made.id || held_[i].made.scope != edit.made.scope)
            continue;
        first.undo = held_[i].undo;
        at = i;
        break;
    }
    if (at == row_after(count_)) {
        if (count_ < kHeld)
            count_ += kOneRow;
        at = last_row(count_);
    }
    std::ranges::copy_backward(held_.prefix(at.before()), held_.prefix(at.next().before()).end());
    held_[RowIndex{}] = first;
}

std::span<const RecentEdits::Entry> RecentEdits::newest_first() const noexcept {
    TASTY_SEAT_BODY(RecentEdits);
    return held_.prefix(count_);
}

infra::OptRef<const RecentEdits::Entry> RecentEdits::find(RowIndex at) const noexcept {
    TASTY_SEAT_BODY(RecentEdits);
    if (!count_.contains(at))
        return {};
    return infra::OptRef<const Entry>{held_[at]};
}

std::optional<svc::IniEdit> RecentEdits::take_undo(RowIndex at) noexcept {
    TASTY_SEAT_BODY(RecentEdits);
    if (!count_.contains(at))
        return std::nullopt;
    const svc::IniEdit undo = held_[at].undo;
    const std::span<Entry> held = held_.prefix(count_);
    std::ranges::copy(infra::affine::from(held, at.next()), infra::affine::from(held, at).begin());
    count_ -= kOneRow;
    held_[row_after(count_)] = Entry{};
    return undo;
}

}
