// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/recent_launch.h"

#include <array>
#include <optional>

#include "app/cmd_verb_sink.h"
#include "app/mgl.h"
#include "app/session_identity.h"
#include "infra/ascii.h"
#include "infra/indexed_array.h"
#include "infra/tally.h"
#include "proto/types.h"
#include "ui/confirm_launch.h"
#include "ui/confirm_page.h"
#include "ui/hd_page0_walk.h"
#include "ui/hd_plan_inputs.h"
#include "ui/now_playing.h"
#include "ui/option_item.h"
#include "ui/page_context.h"
#include "ui/settings/settings_port.h"
#include "ui/slot_focus.h"

namespace mister::ui {
namespace {

constexpr std::array<std::string_view, 2> kYesNo{"Yes", "No"};

static_assert(
    infra::at_index(kYesNo, RecentLaunch::row_of(RecentLaunch::YesNo::Yes)) == "Yes"
    && infra::at_index(kYesNo, RecentLaunch::row_of(RecentLaunch::YesNo::No)) == "No"
);

std::optional<app::Mgl> document_of(const app::recents::RecentGames::Record& r) {
    const std::optional<proto::FileSlotDigit> digit = proto::FileSlotDigit::from(r.row.index);
    if (!digit)
        return std::nullopt;
    app::Mgl doc;
    (void)doc.rbf.assign(r.rbf);
    (void)doc.path.assign(r.path);
    doc.slot = r.row.kind;
    doc.index = *digit;
    doc.delay_s = app::DelaySeconds{};
    return doc;
}

}

RecentLaunch::RecentLaunch(const HdPlanInputs& in)
    : running_core_(app::recents::recent_core_name(in.at.menu.now_playing.core_image())),
      env_(HdPage0Walk::page0_of(in.env)),
      front_end_(in.front_end) {
    TASTY_SEAT_BODY(RecentLaunch);
    if (front_end_)
        return;
    if (!page0_.run(in.at.menu.items, in.env, true, PlaceFacts{}, in.at)) {
        refusals_.add();
        return;
    }
    picks_.emplace(env_, in.at.ctx.files);
}

bool RecentLaunch::asks_first(const app::recents::RecentGames::Record& r) const {
    TASTY_SEAT_BODY(RecentLaunch);
    if (front_end_)
        return false;
    if (r.load == app::XmlKind::Mra)
        return true;
    return !(slot_for_(r) && picks_);
}

infra::OptRef<const OptionItem> RecentLaunch::slot_for_(
    const app::recents::RecentGames::Record& r
) const {
    if (!infra::ieq(r.core, running_core_))
        return {};
    return page0_.slot_row(r.row);
}

Transition RecentLaunch::launch(const app::recents::RecentGames::Record& r, PageCall& at) {
    TASTY_SEAT_BODY(RecentLaunch);

    if (r.load == app::XmlKind::Mra) {
        if (at.ctx.settings && !at.ctx.settings->edits_sent_first()) {
            refusals_.add();
            return Transition{};
        }
        if (!at.ctx.route
            || !at.ctx.route->on(
                app::CmdVerb::LoadCore{r.core_image, app::CmdVerb::RbfOrMra::Mra}
            )) {
            refusals_.add();
            return Transition{};
        }
        return Transition::close_all();
    }

    if (const infra::OptRef<const OptionItem> slot = slot_for_(r); slot && picks_) {
        return picks_->pick(*slot, r.path, at);
    }

    const std::optional<app::Mgl> doc = document_of(r);
    if (!doc)
        return Transition::close_all();
    if (at.ctx.settings && !at.ctx.settings->edits_sent_first()) {
        refusals_.add();
        return Transition{};
    }
    if (!at.ctx.route || !at.ctx.route->on(*doc)) {
        refusals_.add();
        return Transition{};
    }
    return Transition::close_all();
}

std::optional<Transition> RecentLaunch::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(RecentLaunch);
    return picks_ ? picks_->answer(answer, at) : std::nullopt;
}

AskId RecentLaunch::mint(PageCall& at) noexcept {
    TASTY_SEAT_BODY(RecentLaunch);
    return at.ctx.launches.confirm ? at.ctx.launches.confirm->mint() : AskId{};
}

Transition RecentLaunch::ask(AskId id, std::string_view title, ConfirmLines body, PageCall& at) {
    TASTY_SEAT_BODY(RecentLaunch);
    if (!at.ctx.launches.confirm) {
        refusals_.add();
        return Transition{};
    }
    ConfirmPage::Spec spec{};
    spec.title = title;
    spec.body = std::move(body);
    spec.choices = kYesNo;
    spec.ask = id;
    spec.initial = row_of(YesNo::No);
    return at.ctx.launches.confirm->open(PageId::Confirm, spec);
}

infra::Tally RecentLaunch::refusals() const noexcept {
    TASTY_SEAT_BODY(RecentLaunch);
    return refusals_.sum(picks_ ? picks_->refusals() : infra::Tally{});
}

}
