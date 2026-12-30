// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "os/raw_monotonic_clock.h"
#include "ui/page.h"

namespace mister::os {
class IClock;
}

namespace mister::ui {

class MenuLock;

class UnlockPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    UnlockPage() = default;

    PageId id() const override;

    PageFacts facts() const override;
    MenuMask mask(const PageView& at) const override;
    void on_enter(PageCall& at) override;
    bool walk(PageWalk& out, const PageView& at) const override;
    Transition handle(const UiEvent& ev, PageCall& at) override;
    Transition on_tick(PageCall& at) override;

private:
    [[nodiscard]] os::RawMonotonicClock::time_point now(const PageView& at) const noexcept;
    bool done_ = false;
};

std::unique_ptr<Page> make_unlock_page();

}
