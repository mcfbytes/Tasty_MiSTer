// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/recents_clear.h"

#include <array>
#include <string_view>
#include <utility>

#include "os/clock.h"
#include "ui/confirm_launch.h"
#include "ui/confirm_page.h"

namespace mister::ui {

namespace {

constexpr std::array<std::string_view, 8>
    kBody{"", "", "", "", "", "", "        Clear the List?", ""};
constexpr std::array<std::string_view, 2> kChoices{"             No", "             Yes"};
constexpr std::array<std::string_view, 1> kHdBody{"Clear the list?"};
constexpr std::array<std::string_view, 2> kHdChoices{"No", "Yes"};
constexpr RowIndex kNo{0};
constexpr RowIndex kYes{1};

}

Transition RecentsClear::ask(List list, const Seams& seams) {
    TASTY_SEAT_BODY(RecentsClear);
    if (!list.store || !seams.confirm) {
        refusals_.add();
        return Transition{};
    }
    list_ = std::move(list);
    clock_ = seams.clock;
    ConfirmPage::Spec spec{};
    spec.title = list_.title;
    if (seams.tree == OsdTree::Hd) {
        spec.body = kHdBody;
        spec.choices = kHdChoices;
    } else {
        spec.body = kBody;
        spec.choices = kChoices;
    }
    spec.host = infra::opt_ref_of(static_cast<IConfirmHost*>(this));
    spec.initial = kNo;
    return seams.confirm->open(PageId::Confirm, spec);
}

Transition RecentsClear::on_confirm(RowIndex choice) {
    TASTY_SEAT_BODY(RecentsClear);
    if (choice != kYes) {
        phase_ = Phase::Leaving;
        return Transition::pop();
    }
    if (!list_.store || !list_.store->clear(list_.core, list_.id))
        refusals_.add();
    notice_until_ = clock_ ? os::Deadline::in(*clock_, kNoticeHold) : os::Deadline::immediate();
    phase_ = Phase::Clearing;
    return Transition::pop();
}

Transition RecentsClear::on_cancel() {
    TASTY_SEAT_BODY(RecentsClear);
    phase_ = Phase::Leaving;
    return Transition::pop();
}

bool RecentsClear::leaves_now() {
    TASTY_SEAT_BODY(RecentsClear);
    switch (phase_) {
        case Phase::Idle:
            return false;
        case Phase::Left:
            phase_ = Phase::Idle;
            return false;
        case Phase::Clearing:
            if (clock_ && !notice_until_.expired(*clock_))
                return false;
            break;
        case Phase::Leaving:
            break;
    }
    phase_ = Phase::Left;
    return true;
}

}
