// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string_view>

#include "app/script_output.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/browser_host.h"
#include "ui/page.h"

namespace mister::app {
class IBrowseSource;
}

namespace mister::ui {

using IBrowseSource = app::IBrowseSource;

struct BrowserEntry;
struct SessionFacts;
struct ScriptLaunch;
struct PageLaunches;
class SlotStarts;
class CorePort;

class ScriptPickHost final : public IBrowserHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    Transition on_picked(const BrowserEntry& e, std::string_view path, PageCall& at) override;
    Transition on_cancel(PageCall& at) override;

    infra::Tally refusals() const noexcept { return refusals_; }

private:
    [[nodiscard]] PageId page_(const PageView& at) const noexcept;

    infra::Tally refusals_{};
};

}
