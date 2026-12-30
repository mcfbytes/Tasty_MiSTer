// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/core_options_page.h"

#include <memory>
#include <optional>
#include <utility>

#include "ui/page_context.h"
#include "ui/ui_event.h"

namespace mister::ui {

CoreOptionsPage::CoreOptionsPage(
    const proto::ItemTable& table,
    const BuildEnv& env,
    std::string_view title,
    PageCall& at
)
    : desk_(title, env, false),
      view_(std::make_unique<ClassicOptionsView>()) {
    TASTY_SEAT_BODY(CoreOptionsPage);
    first_walk_(table, env, at);
}

CoreOptionsPage::CoreOptionsPage(
    const proto::ItemTable& table,
    const BuildEnv& env,
    std::string_view title,
    const HdOptionsSpec& hd,
    PageCall& at
)
    : desk_(title, env, true),
      view_(std::make_unique<HdOptionsView>(hd, desk_, at)) {
    TASTY_SEAT_BODY(CoreOptionsPage);
    first_walk_(table, env, at);
}

CoreOptionsPage::~CoreOptionsPage() = default;

void CoreOptionsPage::first_walk_(
    const proto::ItemTable& table,
    const BuildEnv& env,
    PageCall& at
) {
    TASTY_SEAT_BODY(CoreOptionsPage);
    desk_.follow(env);
    view_->on_table(table);
    desk_.walk_table(table, view_->walk_env(env));
    view_->on_model_rebuilt(desk_, at);
}

void CoreOptionsPage::rebuild(const proto::ItemTable& table, const BuildEnv& env, PageCall& at) {
    TASTY_SEAT_BODY(CoreOptionsPage);
    desk_.refollow(env);
    view_->on_table(table);

    BuildEnv walked = env;
    walked.manual_available = env.manual_available || desk_.has_manual();
    desk_.walk_table(table, view_->walk_env(walked));
    view_->on_model_rebuilt(desk_, at);
}

void CoreOptionsPage::on_enter(PageCall& at) {
    TASTY_SEAT_BODY(CoreOptionsPage);
    desk_.enter(at);

    view_->on_enter(
        IOptionsView::Entry{.core = desk_.env().core_dir, .conf_gen = desk_.env().conf_gen},
        desk_,
        at
    );
}

Transition CoreOptionsPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(CoreOptionsPage);
    return view_->handle(ev, desk_, at);
}

std::optional<Transition> CoreOptionsPage::on_answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(CoreOptionsPage);
    if (const std::optional<Transition> said = view_->answer(answer, desk_, at))
        return said;
    return desk_.answer_pick(answer, at);
}

}
