// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>

#include "app/autosave_cells.h"
#include "app/disk_relay.h"
#include "app/event.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/coworker.h"

namespace mister::app {

class InfoSink;

class CdSaveNotices final : public infra::xthread::ICoworker {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Wiring {
        infra::OptRef<const DriveTallyCell> tally{};
        infra::OptRef<const MenuFocusCell> menu_focus{};
        InfoSink& info;
    };

    explicit CdSaveNotices(const Wiring& wiring) noexcept;

    void serve() noexcept override;

private:
    struct Seen {
        infra::Tally written{};
        infra::Tally load_failures{};
        infra::Tally blocked{};
        infra::Tally erases_refused{};
        infra::Tally failures{};
    };

    void note_(const cores::DriveTally& now) noexcept;

    Wiring wiring_;
    Seen seen_{};
    std::optional<InfoId> owed_{};
};

}
