// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "svc/types.h"
#include "ui/core_pick_host.h"
#include "ui/page.h"
#include "ui/page_launches.h"

namespace mister::app {
class IBrowseSource;
}

namespace mister::app::recents {
class RecentsStore;
}

namespace mister::ui {

using IBrowseSource = app::IBrowseSource;

struct BrowserLaunch;
struct PageContext;

class CoresEntry final {
    TASTY_SEAT_RESIDENT(Ui);

public:
    Transition open(bool recents_first, PageCall& at);

    [[nodiscard]] std::optional<Transition> answer(const PopupAnswer& answer, PageCall& at);

    infra::Tally refusals() const noexcept {
        TASTY_SEAT_BODY(CoresEntry);
        return refusals_.sum(core_pick_.refusals());
    }

private:
    infra::Tally refusals_{};
    CorePickHost core_pick_{};
    AskId browsing_{};
};

}
