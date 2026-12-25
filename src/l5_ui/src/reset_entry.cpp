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

void ResetEntry::bind(PageContext& ctx) noexcept {
    TASTY_SEAT_BODY(ResetEntry);
    launches_ = infra::OptRef<PageLaunches>{ctx.launches};
    asks_ = ctx.ui_requests;
}

Transition ResetEntry::open(proto::BindGeneration asked_under) {
    TASTY_SEAT_BODY(ResetEntry);
    if (!launches_ || !launches_->confirm) {
        refusals_.add();
        return Transition{};
    }
    asked_under_ = asked_under;
    ConfirmPage::Spec ask{};
    ask.title = kTitle;
    ask.body = kBody;
    ask.choices = kChoices;
    ask.host = infra::opt_ref_of(static_cast<IConfirmHost*>(this));
    ask.initial = kNo;
    return launches_->confirm->open(PageId::Confirm, ask);
}

Transition ResetEntry::on_confirm(RowIndex choice) {
    TASTY_SEAT_BODY(ResetEntry);
    if (choice != kYes)
        return Transition::pop();
    const app::UiRequest::ResetCoreDefaults ask{.scope = app::CoreScope{asked_under_}};
    if (!push_ask(asks_, ask))
        refusals_.add();
    return Transition::close_all();
}

}
