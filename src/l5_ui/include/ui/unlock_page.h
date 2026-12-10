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
    explicit UnlockPage(MenuLock& lock) noexcept : lock_(lock) {}

    PageId id() const override;

    PageFacts facts() const override;
    MenuMask mask() const override;
    void on_enter(PageContext& ctx) override;
    bool walk(PageWalk& out) const override;
    Transition handle(const UiEvent& ev) override;
    Transition on_tick(PageContext& ctx) override;

private:
    [[nodiscard]] os::RawMonotonicClock::time_point now() const noexcept;

    MenuLock& lock_;
    infra::OptRef<const os::IClock> clock_{};
    bool done_ = false;
};

std::unique_ptr<Page> make_unlock_page(MenuLock& lock);

}
