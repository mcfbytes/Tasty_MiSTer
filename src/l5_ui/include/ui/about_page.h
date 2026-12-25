// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <memory>
#include <string>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "os/clock.h"
#include "os/raw_monotonic_clock.h"
#include "ui/osd_backdrop.h"
#include "ui/page.h"
#include "ui/star_field.h"
#include "ui/system_facts.h"

namespace mister::proto {
class ItemTable;
}

namespace mister::ui {

class AboutPage final : public Page {
    TASTY_SEAT_RESIDENT(Ui);

public:
    AboutPage(const SystemFacts& facts, const proto::ItemTable& items);

    PageId id() const override {
        TASTY_SEAT_BODY(AboutPage);
        return PageId::About;
    }

    void on_enter(PageContext& ctx) override;

    Transition on_tick(PageContext& ctx) override;

    PageFacts facts() const override {
        TASTY_SEAT_BODY(AboutPage);
        PageFacts f = kDefaultPageFacts;
        f.wake_every_round = true;
        return f;
    }

    void on_facts(const SystemFacts& facts, const SessionFacts&) override {
        TASTY_SEAT_BODY(AboutPage);
        version_ = facts.version;
    }

    bool walk(PageWalk& out) const override;
    Transition handle(const UiEvent& ev) override;

private:
    [[nodiscard]] std::string row_text_(proto::OsdRow row) const;
    void compose_backdrop_() noexcept;

    os::RawMonotonicClock::time_point now_() const noexcept {
        return clock_ ? clock_->now() : os::RawMonotonicClock::time_point{};
    }

    decltype(SystemFacts::version) version_{};
    std::string core_;
    infra::OptRef<const os::IClock> clock_{};
    os::RawMonotonicClock::time_point opened_{};
    StarField stars_{};
    OsdBackdrop backdrop_{};
};

}
