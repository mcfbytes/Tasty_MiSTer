// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/core_options_page.h"

#include <memory>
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
#include "ui/ui_event.h"

namespace mister::ui {

CoreOptionsPage::CoreOptionsPage(
    const proto::ItemTable& table,
    const BuildEnv& env,
    std::string_view title,
    infra::OptRef<const StatusView> status
)
    : title_(title),
      env_(env),
      status_(status) {
    auto classic = std::make_unique<ClassicOptionsView>(static_cast<IOptionsSurface&>(*this));
    classic_ = infra::OptRef<ClassicOptionsView>{*classic};
    view_ = std::move(classic);
    first_walk_(table, env);
}

CoreOptionsPage::CoreOptionsPage(
    const proto::ItemTable& table,
    const BuildEnv& env,
    std::string_view title,
    infra::OptRef<const StatusView> status,
    const HdOptionsSpec& hd
)
    : title_(title),
      env_(env),
      status_(status) {
    auto view = std::make_unique<HdOptionsView>(static_cast<IOptionsSurface&>(*this), hd);
    hd_ = infra::OptRef<HdOptionsView>{*view};
    view_ = std::move(view);
    first_walk_(table, env);
}

CoreOptionsPage::~CoreOptionsPage() = default;

void CoreOptionsPage::follow_rows_(const BuildEnv& env) {
    TASTY_SEAT_BODY(CoreOptionsPage);
    host_ = env.host;
    media_.follow(env.host, env.conf_gen, env.file_stem);
    env_.image_pick_stays = !hd_ && host_ && host_->image_pick_stays;
}

void CoreOptionsPage::first_walk_(const proto::ItemTable& table, const BuildEnv& env) {
    TASTY_SEAT_BODY(CoreOptionsPage);
    follow_rows_(env);
    if (hd_)
        hd_->on_table(table);
    model_.build(table, view_->walk_env(env));
    view_->on_model_rebuilt();
}

void CoreOptionsPage::rebuild(const proto::ItemTable& table, const BuildEnv& env) {
    TASTY_SEAT_BODY(CoreOptionsPage);
    env_ = SlotPickHost::Env{env};
    follow_rows_(env);
    if (hd_)
        hd_->on_table(table);

    BuildEnv walked = env;
    walked.manual_available = env.manual_available || !manual_.empty();
    model_.build(table, view_->walk_env(walked));
    view_->on_model_rebuilt();
}

void CoreOptionsPage::on_enter(PageContext& ctx) {
    TASTY_SEAT_BODY(CoreOptionsPage);
    asks_ = ctx.ui_requests;
    link_tx_ = ctx.link_tx;
    serial_.bind(ctx);
    manual_viewer_.bind(ctx);
    const std::optional<app::SessionIdentity> id = ctx.identity.copy();
    serial_restart_option_ = id ? id->policy().serial_restart_option : std::nullopt;

    if (picks_) {
        refusals_.add(picks_->refusals());
    }
    media_.enter(ctx);
    const bool opens_on_held = !hd_ && host_ && host_->image_starts_held;
    picks_.emplace(
        env_,
        SlotPickHost::Borrows{
            .asks = ctx.ui_requests,
            .browser = ctx.launches.browser,
            .recents = ctx.recents,
            .names = ctx.names,
            .info = ctx.info,
            .files = infra::OptRef<const svc::Vfs>{ctx.files},
            .starts = ctx.slot_starts,
            .held = opens_on_held ? infra::OptRef<const HeldMedia>{media_}
                                  : infra::OptRef<const HeldMedia>{}
        }
    );
    files_ = infra::OptRef<const svc::Vfs>{ctx.files};

    if (hd_) {
        hd_->on_enter(
            HdOptionsView::Entry{.ctx = ctx, .core = env_.core_dir, .conf_gen = env_.conf_gen}
        );
    }
}

std::string CoreOptionsPage::held_name(const OptionItem& it) const {
    TASTY_SEAT_BODY(CoreOptionsPage);
    constexpr std::size_t kImageChars = 19;
    const std::optional<proto::FileRowId> row = it.file_row();
    if (hd_ || !row || !host_ || host_->held_names == cores::HeldNames::None)
        return {};
    if (host_->held_names == cores::HeldNames::ImagesAndLoads
        && row->kind == proto::FileRowKind::File) {
        if (!files_)
            return {};
        const std::string path = app::read_remembered_path(*files_, env_.file_stem, *row);
        return std::string{infra::basename(path)};
    }
    return media_.name(row->index).substr(0, kImageChars);
}

Transition CoreOptionsPage::open_manual(std::string_view) {
    TASTY_SEAT_BODY(CoreOptionsPage);
    if (manual_.empty()) {
        refuse();
        return Transition{};
    }
    return manual_viewer_.show(manual_);
}

Transition CoreOptionsPage::handle(const UiEvent& ev) {
    TASTY_SEAT_BODY(CoreOptionsPage);
    return view_->handle(ev);
}

std::string_view CoreOptionsPage::heading() const {
    TASTY_SEAT_BODY(CoreOptionsPage);
    return title_;
}

proto::FieldValue CoreOptionsPage::field(BitField bits) const {
    TASTY_SEAT_BODY(CoreOptionsPage);
    return status_field(bits);
}

StatusView CoreOptionsPage::live_words() const {
    TASTY_SEAT_BODY(CoreOptionsPage);
    return status_ ? *status_ : StatusView{};
}

Transition CoreOptionsPage::open_recents(const OptionItem& it) {
    TASTY_SEAT_BODY(CoreOptionsPage);
    if (!picks_) {
        refusals_.add();
        return Transition{};
    }
    return picks_->open_recents(it);
}

void CoreOptionsPage::save_config() {
    TASTY_SEAT_BODY(CoreOptionsPage);
    if (!push_ask(asks_, app::UiRequest::SaveConfig{}))
        refusals_.add();
}

void CoreOptionsPage::refuse() {
    TASTY_SEAT_BODY(CoreOptionsPage);
    refusals_.add();
}

void CoreOptionsPage::write_status(BitField bits, proto::FieldValue value) {
    TASTY_SEAT_BODY(CoreOptionsPage);
    if (!push_op(proto::LinkOp::WriteStatus{.field = bits, .value = value}))
        return;

    if (serial_restart_option_ == bits.start)
        serial_.restart();
}

void CoreOptionsPage::toggle(BitField bits, bool ex) {
    TASTY_SEAT_BODY(CoreOptionsPage);
    const app::UiRequest::ResetCore ask{
        .edge = proto::ResetEdge::osd_toggle(bits.start, ex),
        .scope = app::CoreScope{env_.conf_gen}
    };
    if (!push_ask(asks_, ask))
        refusals_.add();
}

template <class A>
bool CoreOptionsPage::push_op(const A& op) {
    if (!link_tx_ || !link_tx_->push(op)) {
        refusals_.add();
        return false;
    }
    return true;
}

Transition CoreOptionsPage::open_browser(const OptionItem& it) {
    TASTY_SEAT_BODY(CoreOptionsPage);
    if (!picks_) {
        refusals_.add();
        return Transition{};
    }
    return picks_->open(it);
}

PageId CoreOptionsPage::core_page(CorePage which) const {
    TASTY_SEAT_BODY(CoreOptionsPage);
    const bool hd = id() == PageId::HdCoreSettings;
    switch (which) {
        case CorePage::SubPage:
            return id();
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
