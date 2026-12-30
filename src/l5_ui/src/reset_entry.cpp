// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/reset_entry.h"

#include <array>
#include <string_view>

#include "app/ui_request.h"
#include "app/ui_request_ring.h"
#include "ui/confirm_launch.h"
#include "ui/confirm_page.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"

namespace mister::ui {

namespace {

constexpr std::string_view kTitle = "Reset";
constexpr std::array<std::string_view, 3> kBody{"", "       Reset settings?", ""};
constexpr std::array<std::string_view, 2> kChoices{"             yes", "             no"};
constexpr RowIndex kYes{0};
constexpr RowIndex kNo{1};

}

Transition ResetEntry::open(proto::BindGeneration asked_under, PageCall& at) {
    TASTY_SEAT_BODY(ResetEntry);
    if (!at.ctx.launches.confirm) {
        refusals_.add();
        return Transition{};
    }
    asked_under_ = asked_under;
    ConfirmPage::Spec ask{};
    ask.title = kTitle;
    ask.body = kBody;
    ask.choices = kChoices;
    asked_ = at.ctx.launches.confirm->mint();
    ask.ask = asked_;
    ask.initial = kNo;
    return at.ctx.launches.confirm->open(PageId::Confirm, ask);
}

std::optional<Transition> ResetEntry::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(ResetEntry);
    const auto confirmed = answer.answering<ConfirmAnswer>(asked_);
    if (!confirmed)
        return std::nullopt;
    return deliver(*confirmed, *this, at);
}

Transition ResetEntry::on_confirm(RowIndex choice, PageCall& at) {
    TASTY_SEAT_BODY(ResetEntry);
    if (choice != kYes)
        return Transition::pop();
    const app::UiRequest::ResetCoreDefaults ask{.scope = app::CoreScope{asked_under_}};
    if (!push_ask(at.ctx.ui_requests, ask))
        refusals_.add();
    return Transition::close_all();
}

}
