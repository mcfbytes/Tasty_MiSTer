// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <string_view>

#include "app/recents/recents_store.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/deadline.h"
#include "ui/confirm_host.h"
#include "ui/osd_tree.h"
#include "ui/page.h"

namespace mister::os {
class IClock;
}

namespace mister::ui {

struct ConfirmLaunch;

class RecentsClear final : private IConfirmHost {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct List {
        infra::OptRef<app::recents::RecentsStore> store{};
        std::string core;
        app::recents::RecentsStore::ListId id{};
        std::string_view title;
    };

    struct Seams {
        infra::OptRef<ConfirmLaunch> confirm{};
        infra::OptRef<const os::IClock> clock{};
        OsdTree tree = OsdTree::Classic;
    };

    static constexpr std::chrono::seconds kNoticeHold{1};

    Transition ask(List list, const Seams& seams);

    [[nodiscard]] bool leaves_now();

    [[nodiscard]] bool clearing() const noexcept { return phase_ == Phase::Clearing; }

    [[nodiscard]] bool answered() const noexcept {
        return phase_ == Phase::Clearing || phase_ == Phase::Leaving;
    }

    [[nodiscard]] bool wants_round() const noexcept { return phase_ != Phase::Idle; }

    infra::Tally refusals() const noexcept {
        TASTY_SEAT_BODY(RecentsClear);
        return refusals_;
    }

private:
    enum class Phase : std::uint8_t { Idle, Clearing, Leaving, Left };

    Transition on_confirm(RowIndex choice) override;
    Transition on_cancel() override;

    List list_{};
    infra::OptRef<const os::IClock> clock_{};
    Phase phase_ = Phase::Idle;
    os::Deadline notice_until_ = os::Deadline::immediate();
    infra::Tally refusals_{};
};

}
