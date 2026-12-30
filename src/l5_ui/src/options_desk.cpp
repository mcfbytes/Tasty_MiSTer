// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/options_desk.h"

#include <optional>
#include <string>
#include <utility>

#include "app/remembered_path.h"
#include "infra/path_parts.h"
#include "app/identity_latch.h"
#include "app/session_identity.h"
#include "ui/dips_page.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"
#include "ui/saved_baseline.h"

namespace mister::ui {

OptionsDesk::OptionsDesk(std::string_view title, const BuildEnv& env, bool hd_tree)
    : title_(title),
      env_(env),
      hd_tree_(hd_tree) {
    TASTY_SEAT_BODY(OptionsDesk);
}

void OptionsDesk::follow(const BuildEnv& env) {
    TASTY_SEAT_BODY(OptionsDesk);
    host_ = env.host;
    media_.follow(env.host, env.conf_gen, env.file_stem);
    env_.image_pick_stays = !hd_tree_ && host_ && host_->image_pick_stays;
}

void OptionsDesk::refollow(const BuildEnv& env) {
    TASTY_SEAT_BODY(OptionsDesk);
    env_ = SlotPickHost::Env{env};
    follow(env);
    if (picks_)
        picks_->follow(env_);
}

void OptionsDesk::walk_table(const proto::ItemTable& table, const BuildEnv& walked) {
    TASTY_SEAT_BODY(OptionsDesk);
    model_.build(table, walked);
}

void OptionsDesk::enter(PageCall& at) {
    TASTY_SEAT_BODY(OptionsDesk);
    const std::optional<app::SessionIdentity> id = at.ctx.identity.copy();
    serial_restart_option_ = id ? id->policy().serial_restart_option : std::nullopt;

    const AskId open = picks_ ? picks_->held_ask() : AskId{};
    if (picks_) {
        refusals_.add(picks_->refusals());
    }
    media_.enter(at);
    picks_.emplace(env_, at.ctx.files);
    picks_->hold_ask(open);
}

std::optional<Transition> OptionsDesk::answer_pick(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(OptionsDesk);
    return picks_ ? picks_->answer(answer, at) : std::nullopt;
}

void OptionsDesk::offer_manual(std::string rel) noexcept {
    TASTY_SEAT_BODY(OptionsDesk);
    manual_ = std::move(rel);
}

bool OptionsDesk::has_manual() const noexcept {
    TASTY_SEAT_BODY(OptionsDesk);
    return !manual_.empty();
}

const SlotPickHost::Env& OptionsDesk::env() const noexcept {
    TASTY_SEAT_BODY(OptionsDesk);
    return env_;
}

infra::Tally OptionsDesk::refusals() const noexcept {
    TASTY_SEAT_BODY(OptionsDesk);
    return refusals_.sum(picks_ ? picks_->refusals() : infra::Tally{})
        .sum(serial_.refusals())
        .sum(manual_viewer_.refusals());
}

const OptionsModel& OptionsDesk::model() const {
    TASTY_SEAT_BODY(OptionsDesk);
    return model_;
}

std::string OptionsDesk::held_name(const OptionItem& it, const PageView& at) const {
    TASTY_SEAT_BODY(OptionsDesk);
    constexpr std::size_t kImageChars = 19;
    const std::optional<proto::FileRowId> row = it.file_row();
    if (hd_tree_ || !row || !host_ || host_->held_names == cores::HeldNames::None)
        return {};
    if (host_->held_names == cores::HeldNames::ImagesAndLoads
        && row->kind == proto::FileRowKind::File) {
        const std::string path = app::read_remembered_path(at.ctx.files, env_.file_stem, *row);
        return std::string{infra::basename(path)};
    }
    return media_.name(row->index, at).substr(0, kImageChars);
}

Transition OptionsDesk::open_manual(std::string_view, PageCall& at) {
    TASTY_SEAT_BODY(OptionsDesk);
    if (manual_.empty()) {
        refuse();
        return Transition{};
    }
    return manual_viewer_.show(manual_, at);
}

std::string_view OptionsDesk::heading() const {
    TASTY_SEAT_BODY(OptionsDesk);
    return title_;
}

proto::FieldValue OptionsDesk::field(BitField bits, const PageView& at) const {
    TASTY_SEAT_BODY(OptionsDesk);
    return at.menu.status.field(bits);
}

bool OptionsDesk::unsaved(const PageView& at) const {
    TASTY_SEAT_BODY(OptionsDesk);
    return at.menu.baseline.unsaved(at.menu.status);
}

infra::OptRef<const HeldMedia> OptionsDesk::held_start_() const noexcept {
    if (hd_tree_ || !host_ || !host_->image_starts_held)
        return {};
    return infra::OptRef<const HeldMedia>{media_};
}

Transition OptionsDesk::open_recents(const OptionItem& it, PageCall& at) {
    TASTY_SEAT_BODY(OptionsDesk);
    if (!picks_) {
        refusals_.add();
        return Transition{};
    }
    return picks_->open_recents(it, held_start_(), at);
}

void OptionsDesk::save_config(PageCall& at) {
    TASTY_SEAT_BODY(OptionsDesk);
    if (!push_ask(at.ctx.ui_requests, app::UiRequest::SaveConfig{}))
        refusals_.add();
}

void OptionsDesk::refuse() {
    TASTY_SEAT_BODY(OptionsDesk);
    refusals_.add();
}

void OptionsDesk::write_status(BitField bits, proto::FieldValue value, PageCall& at) {
    TASTY_SEAT_BODY(OptionsDesk);
    if (!push_op(proto::LinkOp::WriteStatus{.field = bits, .value = value}, at))
        return;

    if (serial_restart_option_ == bits.start)
        serial_.restart(at);
}

void OptionsDesk::toggle(BitField bits, bool ex, PageCall& at) {
    TASTY_SEAT_BODY(OptionsDesk);
    const app::UiRequest::ResetCore ask{
        .edge = proto::ResetEdge::osd_toggle(bits.start, ex),
        .scope = app::CoreScope{env_.conf_gen}
    };
    if (!push_ask(at.ctx.ui_requests, ask))
        refusals_.add();
}

template <class A>
bool OptionsDesk::push_op(const A& op, PageCall& at) {
    if (!at.ctx.link_tx || !at.ctx.link_tx->push(op)) {
        refusals_.add();
        return false;
    }
    return true;
}

Transition OptionsDesk::open_browser(const OptionItem& it, PageCall& at) {
    TASTY_SEAT_BODY(OptionsDesk);
    if (!picks_) {
        refusals_.add();
        return Transition{};
    }
    return picks_->open(it, SlotPickHost::Browse{.held = held_start_()}, at);
}

PageId OptionsDesk::core_page(CorePage which) const {
    TASTY_SEAT_BODY(OptionsDesk);
    const bool hd = hd_tree_;
    switch (which) {
        case CorePage::SubPage:
            return hd ? PageId::HdCoreSettings : PageId::CoreOptions;
        case CorePage::Dips:
            return hd ? PageId::HdDips : DipsPage::kId;
        case CorePage::Cheats:
            return hd ? PageId::HdCheats : PageId::Cheats;
        case CorePage::kCount:
            break;
    }
    return PageId::None;
}

}
