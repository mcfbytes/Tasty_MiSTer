// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/slot_pick_host.h"

#include <string>
#include <utility>

#include "app/event.h"
#include "app/info_sink.h"
#include "app/name_config.h"
#include "app/romset_alias_reader.h"
#include "cores/host_policy.h"
#include "infra/ascii.h"
#include "proto/conf_str_file_row.h"
#include "ui/browser_entry.h"
#include "ui/browser_launch.h"
#include "ui/build_env.h"
#include "ui/game_title.h"
#include "ui/held_media.h"
#include "ui/option_item.h"
#include "ui/page_ask.h"

namespace mister::ui {

SlotPickHost::Env::Env(const BuildEnv& env)
    : core_dir(env.core_dir),
      cue_dir(env.cue_dir),
      file_stem(env.file_stem),
      slots(env.slots),
      image_no_zip(env.image_no_zip),
      host(env.host),
      conf_gen(env.conf_gen) {}

SlotPickHost::SlotPickHost(const Env& env, Borrows b)
    : env_(env),
      b_(b),
      romsets_(b.files ? std::make_unique<app::RomsetAliasReader>(*b.files) : nullptr) {}

SlotPickHost::~SlotPickHost() = default;

BrowserSession::Request SlotPickHost::browser_request(
    const OptionItem& it,
    proto::FileRowId row,
    bool offer_recent
) {
    arm_(it, row);
    BrowserSession::Request r;
    r.extensions = it.ext_list;
    r.scan.include_dirs = true;
    r.start_path = start_for_(row, it.store_name);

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
    r.host = infra::opt_ref_of(static_cast<IBrowserHost*>(this));
    r.recents = app::recents::RecentsStore::ListId::of(row);

    if (offer_recent && b_.recents && !b_.recents->load(r.recents_core, *r.recents).empty()) {
        r.recent_entry = true;
    }
    return r;
}

std::string_view SlotPickHost::browse_home_(const OptionItem& it) const noexcept {
    const std::string_view el = it.ext_list;
    const bool cue_row = !env_.cue_dir.empty() && infra::istarts_with(el, "CUE");
    return cue_row ? std::string_view{env_.cue_dir} : std::string_view{env_.core_dir};
}

std::string SlotPickHost::start_for_(proto::FileRowId row, bool stored) const {

    if (b_.held && row.kind == proto::FileRowKind::Mount)
        return b_.held->path(row.index);
    if (b_.starts) {
        const std::string_view last = b_.starts->get(env_.conf_gen, row);
        if (!last.empty())
            return std::string{last};
    }
    if (stored && b_.files)
        return app::read_remembered_path(*b_.files, env_.file_stem, row);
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

bool SlotPickHost::has_recents(const OptionItem& it) const {
    if (!b_.recents)
        return false;
    const std::optional<RecentsRef> ref = recents_ref(it);
    return ref && !b_.recents->load(ref->core, ref->id).empty();
}

Transition SlotPickHost::open(const OptionItem& it, bool offer_recent) {
    const std::optional<proto::FileRowId> row = it.file_row();
    if (!row || !b_.browser) {
        refusals_.add();
        return Transition{};
    }
    return b_.browser->open(PageId::Browser, browser_request(it, *row, offer_recent));
}

Transition SlotPickHost::open_recents(const OptionItem& it) {
    const std::optional<proto::FileRowId> row = it.file_row();
    if (!row || !b_.browser || !b_.recents) {
        refusals_.add();
        return Transition{};
    }
    BrowserSession::Request r = browser_request(it, *row, false);
    if (b_.recents->load(r.recents_core, *r.recents).empty())
        return Transition{};
    r.recents_first = true;
    return b_.browser->open(PageId::Browser, static_cast<BrowserSession::Request&&>(r));
}

Transition SlotPickHost::pick(const OptionItem& it, std::string_view path) {
    TASTY_SEAT_BODY(SlotPickHost);
    const std::optional<proto::FileRowId> row = it.file_row();
    if (path.empty() || !row) {
        refusals_.add();
        return Transition{};
    }
    arm_(it, *row);
    BrowserEntry entry;
    entry.altname = game_title(path);
    return on_picked(entry, path);
}

Transition SlotPickHost::eject(const OptionItem& it) {
    TASTY_SEAT_BODY(SlotPickHost);
    const std::optional<proto::FileRowId> row = it.file_row();
    if (!row || !b_.asks || !env_.ejects(*row)) {
        refusals_.add();
        return Transition{};
    }
    arm_(it, *row);
    unmount_(*row);
    return Transition::pop();
}

bool SlotPickHost::Env::ejects(proto::FileRowId row) const noexcept {
    TASTY_SEAT_BODY(Env);
    return row.kind == proto::FileRowKind::Mount
        || cores::unloads(cores::policy_of(host), row.index);
}

void SlotPickHost::unmount_(proto::FileRowId row) {
    if (b_.starts)
        b_.starts->forget(env_.conf_gen, row);
    if (pending_store_ && b_.names && !b_.names->save_path(env_.file_stem, row, {})) {
        refusals_.add();
    }
    const app::UiRequest::UnmountImage ask{
        .index = row.index,
        .row = row.kind,
        .scope = {env_.conf_gen}
    };
    if (!push_ask(b_.asks, ask))
        refusals_.add();
}

Transition SlotPickHost::on_picked(const BrowserEntry& e, std::string_view path) {
    TASTY_SEAT_BODY(SlotPickHost);
    if (!b_.asks || path.empty() || !pending_row_) {
        refusals_.add();
        return Transition::close_all();
    }

    if (b_.recents) {
        const app::recents::RecentsStore::ListId id = app::recents::RecentsStore::ListId::of(
            *pending_row_
        );
        if (!b_.recents->update(env_.file_stem.view(), id, path, e.altname))
            refusals_.add();
    }
    if (pending_store_ && b_.names) {
        if (!b_.names->save_path(env_.file_stem, *pending_row_, path))
            refusals_.add();
    }
    if (b_.starts)
        b_.starts->set(env_.conf_gen, *pending_row_, path);

    switch (pending_row_->kind) {
        case proto::FileRowKind::Mount:
            if (!push_ask(
                    b_.asks,
                    app::UiRequest::MountImage{
                        .index = pending_row_->index,
                        .shown_word = shown_word_(path),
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
            if (!push_ask(b_.asks, ask, path)) {
                refusals_.add();
                return Transition::close_all();
            }
            return Transition::close_all();
        }
    }
    return Transition::close_all();
}

Transition SlotPickHost::on_cancel() {
    TASTY_SEAT_BODY(SlotPickHost);
    return Transition::pop();
}

Transition SlotPickHost::on_eject() {
    TASTY_SEAT_BODY(SlotPickHost);
    if (!pending_row_ || !env_.ejects(*pending_row_)) {
        refusals_.add();
        return Transition{};
    }
    unmount_(*pending_row_);
    return pending_row_->kind == proto::FileRowKind::File ? Transition::close_all()
                                                          : Transition::pop();
}

Transition SlotPickHost::on_clear() {
    TASTY_SEAT_BODY(SlotPickHost);
    if (!pending_store_ || !b_.names || !pending_row_) {
        refusals_.add();
        return Transition{};
    }
    if (!b_.names->save_path(env_.file_stem, proto::FileRowId::file(pending_row_->index), {})) {
        refusals_.add();
    }
    if (b_.starts)
        b_.starts->forget(env_.conf_gen, *pending_row_);
    if (b_.info)
        b_.info->info(app::InfoId::OptionCleared);
    return Transition::close_all();
}

}
