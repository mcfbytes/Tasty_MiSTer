// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_focus_memory.h"

namespace mister::ui {

std::optional<HdFocusMemory::Focus> HdFocusMemory::recall(FocusKey key) const noexcept {
    TASTY_SEAT_BODY(HdFocusMemory);
    for (const Entry& e : entries_) {
        if (e.matches(key))
            return e.focus;
    }
    return std::nullopt;
}

void HdFocusMemory::remember(FocusKey key, Focus focus) noexcept {
    TASTY_SEAT_BODY(HdFocusMemory);
    for (Entry& e : entries_) {
        if (e.matches(key)) {
            e.focus = focus;
            return;
        }
    }
    if (entries_.try_push_back(Entry{key, focus}) != nullptr)
        return;
    entries_[oldest_] = Entry{key, focus};
    oldest_ = next_entry(oldest_);
    evictions_.add();
}

void HdFocusMemory::clear() noexcept {
    TASTY_SEAT_BODY(HdFocusMemory);
    entries_.clear();
    oldest_ = 0;
}

}
