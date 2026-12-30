// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/services_view.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "ui/system_facts.h"

namespace mister::app {
class UiRequestRing;
}

namespace mister::ui {

class StatusPort;
struct PageContext;
struct PageCall;
struct PageView;

class StorageEntry final {
    TASTY_SEAT_RESIDENT(Ui);

public:
    [[nodiscard]] app::StorageDevice target(
        const SystemFacts& facts,
        const PageView& at
    ) const noexcept;

    [[nodiscard]] bool blocked(const SystemFacts& facts, const PageView& at) const noexcept;

    void press(const SystemFacts& facts, PageCall& at) noexcept;

    infra::Tally refusals() const noexcept {
        TASTY_SEAT_BODY(StorageEntry);
        return refusals_;
    }

private:
    infra::Tally refusals_{};
};

}
