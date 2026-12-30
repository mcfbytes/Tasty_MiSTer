// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/recents_clear.h"

#include <array>
#include <string_view>
#include <utility>

#include "os/clock.h"
#include "ui/confirm_launch.h"
#include "ui/confirm_page.h"
#include "ui/page_context.h"
#include "ui/page_launches.h"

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

Transition RecentsClear::ask(List list, OsdTree tree, PageCall& at) {
    TASTY_SEAT_BODY(RecentsClear);
    if (!at.ctx.recents || !at.ctx.launches.confirm) {
        refusals_.add();
        return Transition{};
    }
    list_ = std::move(list);
    ConfirmPage::Spec spec{};
    spec.title = list_.title;
    if (tree == OsdTree::Hd) {
        spec.body = kHdBody;
        spec.choices = kHdChoices;
    } else {
        spec.body = kBody;
        spec.choices = kChoices;
    }
    asked_ = at.ctx.launches.confirm->mint();
    spec.ask = asked_;
    spec.initial = kNo;
    return at.ctx.launches.confirm->open(PageId::Confirm, spec);
}

std::optional<Transition> RecentsClear::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(RecentsClear);
    const auto confirmed = answer.answering<ConfirmAnswer>(asked_);
    if (!confirmed)
        return std::nullopt;
    return deliver(*confirmed, *this, at);
}

Transition RecentsClear::on_confirm(RowIndex choice, PageCall& at) {
    TASTY_SEAT_BODY(RecentsClear);
    if (choice != kYes) {
        phase_ = Phase::Leaving;
        return Transition::pop();
    }
    if (!at.ctx.recents || !at.ctx.recents->clear(list_.core, list_.id))
        refusals_.add();
    notice_until_ = at.ctx.clock ? os::Deadline::in(*at.ctx.clock, kNoticeHold)
                                 : os::Deadline::immediate();
    phase_ = Phase::Clearing;
    return Transition::pop();
}

Transition RecentsClear::on_cancel(PageCall&) {
    TASTY_SEAT_BODY(RecentsClear);
    phase_ = Phase::Leaving;
    return Transition::pop();
}

bool RecentsClear::leaves_now(PageCall& at) {
    TASTY_SEAT_BODY(RecentsClear);
    switch (phase_) {
        case Phase::Idle:
            return false;
        case Phase::Left:
            phase_ = Phase::Idle;
            return false;
        case Phase::Clearing:
            if (at.ctx.clock && !notice_until_.expired(*at.ctx.clock))
                return false;
            break;
        case Phase::Leaving:
            break;
    }
    phase_ = Phase::Left;
    return true;
}

}
