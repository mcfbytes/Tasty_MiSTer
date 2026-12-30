// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/slot_pick_host.h"

#include <array>
#include <string>
#include <string_view>
#include <utility>

#include "app/event.h"
#include "app/info_sink.h"
#include "app/name_config.h"
#include "app/romset_alias_reader.h"
#include "app/slot_holding.h"
#include "cores/host_policy.h"
#include "infra/ascii.h"
#include "infra/path_parts.h"
#include "proto/conf_str_file_row.h"
#include "ui/browser_entry.h"
#include "ui/browser_launch.h"
#include "ui/build_env.h"
#include "ui/confirm_launch.h"
#include "ui/confirm_page.h"
#include "ui/core_port.h"
#include "ui/game_title.h"
#include "ui/held_media.h"
#include "ui/option_item.h"
#include "ui/page_ask.h"
#include "ui/osd_tree.h"
#include "ui/page_context.h"
#include "ui/page_launches.h"

namespace mister::ui {
namespace {

constexpr std::array<std::string_view, 8>
    kRestartBody{"", "", "", "", "", "  Another disc is picked.", "      Restart with it?", ""};
constexpr std::array<std::string_view, 2> kRestartChoices{"             No", "             Yes"};
constexpr std::array<std::string_view, 2> kHdRestartBody{
    "Another disc is picked.",
    "Restart with it?"
};
constexpr std::array<std::string_view, 2> kHdRestartChoices{"No", "Yes"};
constexpr RowIndex kNo{0};
constexpr RowIndex kYes{1};

}

SlotPickHost::Env::Env(const BuildEnv& env)
    : core_dir(env.core_dir),
      cue_dir(env.cue_dir),
      file_stem(env.file_stem),
      slots(env.slots),
      image_no_zip(env.image_no_zip),
      host(env.host),
      conf_gen(env.conf_gen) {}

SlotPickHost::SlotPickHost(Env env, const svc::Vfs& files)
    : env_(std::move(env)),
      romsets_(std::make_unique<app::RomsetAliasReader>(files)) {}

SlotPickHost::~SlotPickHost() = default;

BrowserSession::Request SlotPickHost::browser_request(
    const OptionItem& it,
    proto::FileRowId row,
    const Browse& how,
    PageCall& at
) {
    arm_(it, row);
    BrowserSession::Request r;
    r.extensions = it.ext_list;
    r.scan.include_dirs = true;
    r.start_path = start_for_(row, it.store_name, how.held, at.view());

    r.games_dir = browse_home_(it);
    r.recents_core = env_.file_stem.view();
    r = it.shape_browse(
        std::move(r),
        OptionItem::BrowseFacts{
            .slots = env_.slots,
            .image_no_zip = env_.image_no_zip,
            .romsets = infra::opt_ref_of(romsets_.get()),
            .unloads = env_.ejects(row)
        }
    );
    if (at.ctx.launches.browser)
        browsing_ = at.ctx.launches.browser->mint();
    r.ask = browsing_;
    r.recents = app::recents::RecentsStore::ListId::of(row);

    if (how.offer_recent
        && at.ctx.recents
        && !at.ctx.recents->load(r.recents_core, *r.recents).empty()) {
        r.recent_entry = true;
    }
    return r;
}

std::string_view SlotPickHost::browse_home_(const OptionItem& it) const noexcept {
    const std::string_view el = it.ext_list;
    const bool cue_row = !env_.cue_dir.empty() && infra::istarts_with(el, "CUE");
    return cue_row ? std::string_view{env_.cue_dir} : std::string_view{env_.core_dir};
}

std::string SlotPickHost::start_for_(
    proto::FileRowId row,
    bool stored,
    infra::OptRef<const HeldMedia> held,
    const PageView& at
) const {

    if (held && row.kind == proto::FileRowKind::Mount)
        return held->path(row.index, at);
    if (at.ctx.slot_starts) {
        const std::string_view last = at.ctx.slot_starts->get(env_.conf_gen, row);
        if (!last.empty())
            return std::string{last};
    }
    if (stored)
        return app::read_remembered_path(at.ctx.files, env_.file_stem, row);
    return {};
}

void SlotPickHost::arm_(const OptionItem& it, proto::FileRowId row) noexcept {
    pending_row_ = row;
    pending_item_ = it.item;
    pending_gen_ = env_.conf_gen;
    pending_store_ = it.store_name;
    pending_entry_.reset();
    if (it.selectable_index)
        pending_entry_ = it.selectable_index->menu_entry();
    pending_ext_ = it.ext_list;
}

infra::Niche<app::ShownPickWord> SlotPickHost::shown_word_(std::string_view path) const {
    if (!pending_entry_)
        return {};
    return app::ShownPickWord{pending_entry_->word(proto::ext_subindex(path, pending_ext_))};
}

std::optional<SlotPickHost::RecentsRef> SlotPickHost::recents_ref(const OptionItem& it) const {
    const std::optional<proto::FileRowId> row = it.file_row();
    if (!row)
        return std::nullopt;
    return RecentsRef{
        .id = app::recents::RecentsStore::ListId::of(*row),
        .core = std::string{env_.file_stem.view()}
    };
}

bool SlotPickHost::has_recents(const OptionItem& it, const PageView& at) const {
    if (!at.ctx.recents)
        return false;
    const std::optional<RecentsRef> ref = recents_ref(it);
    return ref && !at.ctx.recents->load(ref->core, ref->id).empty();
}

Transition SlotPickHost::open(const OptionItem& it, const Browse& how, PageCall& at) {
    const std::optional<proto::FileRowId> row = it.file_row();
    if (!row || !at.ctx.launches.browser) {
        refusals_.add();
        return Transition{};
    }
    return at.ctx.launches.browser->open(PageId::Browser, browser_request(it, *row, how, at));
}

Transition SlotPickHost::open_recents(
    const OptionItem& it,
    infra::OptRef<const HeldMedia> held,
    PageCall& at
) {
    const std::optional<proto::FileRowId> row = it.file_row();
    if (!row || !at.ctx.launches.browser || !at.ctx.recents) {
        refusals_.add();
        return Transition{};
    }
    BrowserSession::Request r = browser_request(it, *row, Browse{.held = held}, at);
    if (at.ctx.recents->load(r.recents_core, *r.recents).empty())
        return Transition{};
    r.recents_first = true;
    return at.ctx.launches.browser->open(
        PageId::Browser,
        static_cast<BrowserSession::Request&&>(r)
    );
}

Transition SlotPickHost::pick(const OptionItem& it, std::string_view path, PageCall& at) {
    TASTY_SEAT_BODY(SlotPickHost);
    const std::optional<proto::FileRowId> row = it.file_row();
    if (path.empty() || !row) {
        refusals_.add();
        return Transition{};
    }
    arm_(it, *row);
    BrowserEntry entry;
    entry.altname = game_title(path);
    return on_picked(entry, path, at);
}

Transition SlotPickHost::eject(const OptionItem& it, PageCall& at) {
    TASTY_SEAT_BODY(SlotPickHost);
    const std::optional<proto::FileRowId> row = it.file_row();
    if (!row || !at.ctx.ui_requests || !env_.ejects(*row)) {
        refusals_.add();
        return Transition{};
    }
    arm_(it, *row);
    unmount_(*row, at);
    return Transition::pop();
}

bool SlotPickHost::Env::ejects(proto::FileRowId row) const noexcept {
    TASTY_SEAT_BODY(Env);
    return row.kind == proto::FileRowKind::Mount
        || cores::unloads(cores::policy_of(host), row.index);
}

void SlotPickHost::unmount_(proto::FileRowId row, PageCall& at) {
    if (at.ctx.slot_starts)
        at.ctx.slot_starts->forget(env_.conf_gen, row);
    if (pending_store_ && at.ctx.names && !at.ctx.names->save_path(env_.file_stem, row, {})) {
        refusals_.add();
    }
    const app::UiRequest::UnmountImage ask{
        .index = row.index,
        .row = row.kind,
        .scope = {env_.conf_gen}
    };
    if (!push_ask(at.ctx.ui_requests, ask))
        refusals_.add();
}

Transition SlotPickHost::on_picked(const BrowserEntry& e, std::string_view path, PageCall& at) {
    TASTY_SEAT_BODY(SlotPickHost);
    if (!at.ctx.ui_requests || path.empty() || !pending_row_) {
        refusals_.add();
        return Transition::close_all();
    }
    if (asks_restart_(path, at.view()))
        return ask_restart_(e, path, at);
    return take_pick_(e, path, cores::DiscRestart::ByFolder, at);
}

std::string SlotPickHost::running_disc_(proto::FileRowId row, const PageView& at) const {
    const std::optional<app::SlotHolding> held = at.ctx.core.holding(row, env_.conf_gen);
    if (!held || held->source == app::SlotSource::Empty)
        return {};
    std::string path = start_for_(row, pending_store_, {}, at);
    decltype(app::SlotHolding::name) name{};
    (void)name.assign(infra::basename(path));
    if (name != held->name)
        return {};
    return path;
}

bool SlotPickHost::asks_restart_(std::string_view path, const PageView& at) const {
    const std::optional<cores::DiscFolderRule> rule = cores::policy_of(env_.host).disc_folder;
    if (!rule || !at.ctx.launches.confirm)
        return false;
    if (*pending_row_ != proto::FileRowId::mount(rule->slot))
        return false;
    const std::string running = running_disc_(*pending_row_, at);
    return !running.empty() && rule->asks(at.ctx.files, running, path);
}

Transition SlotPickHost::ask_restart_(const BrowserEntry& e, std::string_view path, PageCall& at) {
    ConfirmPage::Spec spec{};
    spec.title = "Load CD";
    if (at.ctx.session.tree == OsdTree::Hd) {
        spec.body = kHdRestartBody;
        spec.choices = kHdRestartChoices;
    } else {
        spec.body = kRestartBody;
        spec.choices = kRestartChoices;
    }
    spec.ask = at.ctx.launches.confirm->mint();
    spec.initial = kNo;
    asked_pick_ = AskedPick{.ask = spec.ask, .entry = e, .path = std::string{path}};
    return at.ctx.launches.confirm->open(PageId::Confirm, std::move(spec));
}

Transition SlotPickHost::restart_said_(std::optional<RowIndex> choice, PageCall& at) {
    const std::optional<AskedPick> asked = std::exchange(asked_pick_, std::nullopt);
    if (!asked || !choice)
        return Transition::pop();
    if (pending_gen_ != env_.conf_gen) {
        refusals_.add();
        return Transition::close_all();
    }
    (void)take_pick_(
        asked->entry,
        asked->path,
        *choice == kYes ? cores::DiscRestart::Yes : cores::DiscRestart::No,
        at
    );
    return Transition::close_all();
}

Transition SlotPickHost::take_pick_(
    const BrowserEntry& e,
    std::string_view path,
    cores::DiscRestart restart,
    PageCall& at
) {

    if (at.ctx.recents) {
        const app::recents::RecentsStore::ListId id = app::recents::RecentsStore::ListId::of(
            *pending_row_
        );
        if (!at.ctx.recents->update(env_.file_stem.view(), id, path, e.altname))
            refusals_.add();
    }
    if (pending_store_ && at.ctx.names) {
        if (!at.ctx.names->save_path(env_.file_stem, *pending_row_, path))
            refusals_.add();
    }
    if (at.ctx.slot_starts)
        at.ctx.slot_starts->set(env_.conf_gen, *pending_row_, path);

    switch (pending_row_->kind) {
        case proto::FileRowKind::Mount:
            if (!push_ask(
                    at.ctx.ui_requests,
                    app::UiRequest::MountImage{
                        .index = pending_row_->index,
                        .shown_word = shown_word_(path),
                        .restart = restart,
                        .scope = {env_.conf_gen}
                    },
                    path
                ))
                refusals_.add();
            return env_.image_pick_stays ? Transition::pop() : Transition::close_all();
        case proto::FileRowKind::File: {

            const app::UiRequest::LoadFile ask{
                .index = pending_row_->index,
                .item = pending_item_,
                .scope = {pending_gen_}
            };
            if (!push_ask(at.ctx.ui_requests, ask, path)) {
                refusals_.add();
                return Transition::close_all();
            }
            return Transition::close_all();
        }
    }
    return Transition::close_all();
}

Transition SlotPickHost::on_cancel(PageCall&) {
    TASTY_SEAT_BODY(SlotPickHost);
    return Transition::pop();
}

Transition SlotPickHost::on_eject(PageCall& at) {
    TASTY_SEAT_BODY(SlotPickHost);
    if (!pending_row_ || !env_.ejects(*pending_row_)) {
        refusals_.add();
        return Transition{};
    }
    unmount_(*pending_row_, at);
    return pending_row_->kind == proto::FileRowKind::File ? Transition::close_all()
                                                          : Transition::pop();
}

Transition SlotPickHost::on_clear(PageCall& at) {
    TASTY_SEAT_BODY(SlotPickHost);
    if (!pending_store_ || !at.ctx.names || !pending_row_) {
        refusals_.add();
        return Transition{};
    }
    if (!at.ctx.names->save_path(env_.file_stem, proto::FileRowId::file(pending_row_->index), {})) {
        refusals_.add();
    }
    if (at.ctx.slot_starts)
        at.ctx.slot_starts->forget(env_.conf_gen, *pending_row_);
    if (at.ctx.info)
        at.ctx.info->info(app::InfoId::OptionCleared);
    return Transition::close_all();
}

std::optional<Transition> SlotPickHost::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(SlotPickHost);
    if (asked_pick_) {
        if (const auto said = answer.answering<ConfirmAnswer>(asked_pick_->ask))
            return restart_said_(said->choice, at);
    }
    const auto browsed = answer.answering<BrowseAnswer>(browsing_);
    if (!browsed)
        return std::nullopt;
    return deliver(*browsed, *this, at);
}

}
