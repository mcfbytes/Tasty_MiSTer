// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/browser_host.h"
#include "ui/page.h"

namespace mister::app {
class ICmdVerbSink;
}

namespace mister::app::recents {
class RecentsStore;
}

namespace mister::ui {

struct BrowserEntry;

class CorePickHost final : public IBrowserHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    Transition on_picked(const BrowserEntry& e, std::string_view path, PageCall& at) override;
    Transition on_cancel(PageCall& at) override;

    infra::Tally refusals() const noexcept { return refusals_; }

private:
    [[nodiscard]] bool deliver_pick_(std::string_view path, PageCall& at);

    infra::Tally refusals_{};
};

}
