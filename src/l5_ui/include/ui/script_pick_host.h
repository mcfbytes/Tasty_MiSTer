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
    struct Borrows {
        infra::OptRef<PageLaunches> launches{};
        infra::OptRef<const IBrowseSource> storage{};

        infra::OptRef<const SessionFacts> session{};

        infra::OptRef<const app::ScriptOutputCell> script_output{};

        infra::OptRef<SlotStarts> starts{};
        infra::OptRef<const CorePort> core{};
    };

    void bind(Borrows b) noexcept;

    Transition on_picked(const BrowserEntry& e, std::string_view path) override;
    Transition on_cancel() override;

    infra::Tally refusals() const noexcept { return refusals_; }

private:
    [[nodiscard]] PageId page_() const noexcept;

    Borrows b_{};
    infra::Tally refusals_{};
};

}
