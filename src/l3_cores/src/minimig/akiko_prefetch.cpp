// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/minimig/akiko_prefetch.h"

#include <algorithm>

namespace mister::cores::minimig::akiko {

void AkikoPrefetch::invalidate() noexcept {
    TASTY_SEAT_BODY(AkikoPrefetch);
    for (Window& w : *windows_)
        w.base.reset();
}

std::optional<AkikoPrefetch::WindowIndex> AkikoPrefetch::find_(proto::Lba lba) const noexcept {
    for (std::uint8_t i = 0; i < kWindows; ++i) {
        if ((*windows_)[WindowIndex{i}].holds(lba))
            return WindowIndex{i};
    }
    return std::nullopt;
}

AkikoPrefetch::WindowIndex AkikoPrefetch::evict_(std::optional<WindowIndex> keep) const noexcept {
    std::optional<WindowIndex> pick{};
    for (std::uint8_t i = 0; i < kWindows; ++i) {
        const WindowIndex at{i};
        if (at == keep)
            continue;
        const Window& w = (*windows_)[at];
        if (!w.base)
            return at;
        if (!pick || (*windows_)[*pick].stamp.ahead_of(w.stamp))
            pick = at;
    }
    return pick.value_or(WindowIndex{});
}

void AkikoPrefetch::Window::take(proto::Lba at) noexcept {
    base = at;
    ahead = {};
    for (Slot& each : slots)
        each.valid = false;
}

bool AkikoPrefetch::Window::extend(const CdDisc& disc, proto::BlockCount n) noexcept {
    bool any = false;
    const proto::BlockCount to = std::min(ahead + n, kSectors);
    for (; ahead < to; ahead += proto::BlockCount{1}) {
        Slot& next = slot(*base + ahead);
        next.valid = disc.read(*base + ahead, next.frame);
        any = any || next.valid;
    }
    return any;
}

void AkikoPrefetch::read_ahead_(const CdDisc& disc, WindowIndex current) noexcept {
    const Window& now = (*windows_)[current];
    const proto::Lba base = *now.base + kSectors;
    std::optional<WindowIndex> at = find_(base);
    if (!at) {
        at = evict_(current);
        (*windows_)[*at].take(base);
        (*windows_)[*at].stamp = now.stamp;
    }
    (void)(*windows_)[*at].extend(disc, kReadAhead);
}

AkikoPrefetch::Got AkikoPrefetch::get(const CdDisc& disc, proto::Lba lba, RawFrame out) noexcept {
    TASTY_SEAT_BODY(AkikoPrefetch);
    const bool in_a_run = last_ && lba == *last_ + proto::BlockCount{1};
    last_ = lba;
    std::optional<WindowIndex> at = find_(lba);
    if (!at) {
        misses_.add();
        at = evict_();
        Window& w = (*windows_)[*at];
        const proto::Lba base = proto::Lba{} + kSectors * ((lba - proto::Lba{}) / kSectors);
        w.take(base);
        w.ahead = lba - base;
        if (!w.extend(disc, kFirstFill))
            return Got::FillFailed;
    } else {
        hits_.add();
    }
    Window& w = (*windows_)[*at];
    lru_ = lru_.next();
    w.stamp = lru_;
    Window::Slot& slot = w.slot(lba);
    if (!slot.valid) {
        slot.valid = disc.read(lba, slot.frame);
        if (!slot.valid)
            return Got::Unreadable;
    }
    std::ranges::copy(slot.frame, out.begin());
    if (!w.full())
        (void)w.extend(disc, kReadAhead);
    else if (in_a_run)
        read_ahead_(disc, *at);
    return Got::Sector;
}

}
