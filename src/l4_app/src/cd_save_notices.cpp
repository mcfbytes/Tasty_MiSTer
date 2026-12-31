// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/cd_save_notices.h"

#include <array>
#include <utility>

#include "app/info_sink.h"

namespace mister::app {

CdSaveNotices::CdSaveNotices(Wiring wiring) noexcept : wiring_(std::move(wiring)) {}

void CdSaveNotices::note_(const cores::DriveTally& now) noexcept {

    struct Watch {
        infra::Tally cores::DriveTally::* count;
        infra::Tally Seen::* seen;
        InfoId says;
    };

    static constexpr auto kWatched = std::to_array<Watch>({
        {&cores::DriveTally::saves_written, &Seen::written, InfoId::CdSaveWritten},
        {&cores::DriveTally::save_erases_refused,
         &Seen::erases_refused,
         InfoId::CdSaveEraseRefused},
        {&cores::DriveTally::save_failures, &Seen::failures, InfoId::CdSaveFailed},
        {&cores::DriveTally::saves_blocked, &Seen::blocked, InfoId::CdSaveBlocked},
        {&cores::DriveTally::save_load_failures, &Seen::load_failures, InfoId::CdSaveLoadFailed},
    });
    for (const Watch& w : kWatched) {
        const infra::Tally count = now.*w.count;

        if (std::exchange(seen_.*w.seen, count) != count && count != infra::Tally{})
            owed_ = w.says;
    }
}

void CdSaveNotices::serve() noexcept {
    TASTY_SEAT_BODY(CdSaveNotices);
    if (!wiring_.tally)
        return;
    if (const DriveTallyCell::Sample s = wiring_.tally->sample())
        note_(s.value);
    if (!owed_)
        return;

    if (wiring_.menu_focus)
        if (const MenuFocusCell::Sample up = wiring_.menu_focus->sample(); up && up.value)
            return;
    wiring_.info.info(*owed_);
    owed_.reset();
}

}
