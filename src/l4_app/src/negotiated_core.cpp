// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/negotiated_core.h"

#include <algorithm>
#include <memory>
#include <span>

#include "app/cheat_catalog_pack.h"
#include "app/config_rel.h"
#include "app/stream_io.h"
#include "cores/cart_save_reader.h"
#include "cores/cheat_records.h"
#include "cores/core_profile.h"
#include "cores/manifest_doc_role.h"
#include "cores/registry.h"
#include "proto/mgl_option.h"
#include "infra/byte_view.h"

namespace mister::app {

proto::TxSlabId NegotiatedCore::key_names(
    const proto::ConfStr& cs,
    const UiRequest::LoadCore& pending,
    LinkTxChannel<SeatTag::Main>& inbox
) {
    TASTY_SEAT_BODY(NegotiatedCore);
    const std::string_view name = cs.name();

    remembered_stem_ = RememberedStem::of(name, pending_facts_);
    elect_defmra_(cs.default_manifest(), pending);
    const proto::TxSlabId
        cfg = intern_saved_cfg_(effective_name(name, pending_facts_), cs, pending, inbox);

    (void)saved_cfg_stem_.assign(effective_name(name, pending_facts_));
    name_folders_(
        {.own = name,
         .moved = pending_facts_.setname_same_dir ? std::string_view{}
                                                  : pending_facts_.setname.view()}
    );
    return cfg;
}

void NegotiatedCore::name_folders_(const cores::CoreFolders::Names& names) noexcept {
    folders_ = cores::CoreFolders::of(names, cores::profile_for(names.own).home_dir);
}

void NegotiatedCore::latch_mra_facts(const UiRequest::LoadCore& pending) {
    TASTY_SEAT_BODY(NegotiatedCore);
    facts_pending_ = false;
    pending_facts_ = MraFacts{};
    defmra_rel_.clear();
    if (pending.named_by == XmlKind::Mgl) {
        pending_facts_.setname = pending.setname;
        pending_facts_.setname_same_dir = pending.setname_same_dir;
        facts_pending_ = true;
        intern_manifest_({});
        return;
    }
    if (pending.xml != XmlKind::Mra || pending.path.empty()) {
        intern_manifest_({});
        return;
    }
    pending_facts_ = mra_facts_at(vfs_, pending.path.view());
    facts_pending_ = true;
    intern_manifest_(pending.path.view());
}

void NegotiatedCore::forget() noexcept {
    TASTY_SEAT_BODY(NegotiatedCore);

    conf_str_.reset();
    save_probe_.reset();
    cart_save_ = cores::CartSave::Unsaid;
    pending_ram_image_ = {};
    core_live_ = false;
}

bool NegotiatedCore::save_probe_usable(proto::OsdMask m) const noexcept {
    TASTY_SEAT_BODY(NegotiatedCore);
    if (!save_probe_)
        return false;
    const cores::SaveProbeRow& row = save_probe_->row;
    if (row.self_gated)
        return true;
    if (save_port_is_work_ram())
        return false;
    if (conf_str_->save_trigger_usable(save_probe_->trigger, m))
        return true;

    if (!row.hidden_usable(cart_save_))
        return false;
    return conf_str_->save_trigger_usable(save_probe_->trigger, m.without(row.own_autosave));
}

void NegotiatedCore::note_saved_content(std::string_view path) {
    TASTY_SEAT_BODY(NegotiatedCore);
    if (!save_probe_ || save_probe_->row.cart == cores::CartHeader::None)
        return;
    const auto file = vfs_.open(path, svc::OpenMode::Read);
    cart_save_ = file ? cores::read_cart_save(save_probe_->row.cart, **file)
                      : cores::CartSave::Unsaid;
}

void NegotiatedCore::note_build(std::string_view built_from) {
    TASTY_SEAT_BODY(NegotiatedCore);
    made_with_manifest_ = !built_from.empty();
    if (!made_with_manifest_ || !manifest_rel_.assign(built_from))
        manifest_rel_ = PathText{};
}

std::string NegotiatedCore::defmra_elected(
    std::string_view text,
    const UiRequest::LoadCore& pending
) const {
    TASTY_SEAT_BODY(NegotiatedCore);
    if (pending.xml == XmlKind::Mra || pending.named_by == XmlKind::Mgl)
        return {};
    std::string rel = default_manifest_rel(text);
    if (rel.empty() || !vfs_.probe().file_exists(rel))
        return {};
    return rel;
}

std::string_view NegotiatedCore::manifest_text() const noexcept {
    TASTY_SEAT_BODY(NegotiatedCore);
    if (manifest_doc_.empty())
        return {};
    return infra::as_text(std::span(manifest_doc_));
}

infra::OptRef<const cores::CoreFactory> NegotiatedCore::load_row() const {
    TASTY_SEAT_BODY(NegotiatedCore);
    const auto hint = made_with_manifest() ? cores::LoadHint::XmlManifest : cores::LoadHint::None;
    return cores::find_core(core_name().view(), hint);
}

const cores::CoreProfile& NegotiatedCore::loaded_profile() const {
    TASTY_SEAT_BODY(NegotiatedCore);
    const auto hint = made_with_manifest() ? cores::LoadHint::XmlManifest : cores::LoadHint::None;
    return cores::profile_for(core_name().view(), hint);
}

const cores::CoreProfile& NegotiatedCore::named_profile() const {
    TASTY_SEAT_BODY(NegotiatedCore);
    return cores::profile_for(core_name().view());
}

bool NegotiatedCore::owns_loader() const {
    TASTY_SEAT_BODY(NegotiatedCore);
    const auto row = load_row();
    return row && row->has_loader();
}

void NegotiatedCore::intern_manifest_(std::string_view rel) {
    manifest_doc_ = read_manifest_(rel);
    pack_manifest_cheats_(manifest_doc_);
}

std::vector<std::uint8_t> NegotiatedCore::read_manifest_(std::string_view rel) const {
    TASTY_SEAT_BODY(NegotiatedCore);
    if (rel.empty())
        return {};
    const auto role = cores::manifest_doc_role();
    const proto::FileSize max_doc = role ? proto::FileSize{role->doc_max()} : kManifestDocMax;

    auto doc = read_file(vfs_, rel, max_doc);
    return doc ? std::move(*doc) : std::vector<std::uint8_t>{};
}

void NegotiatedCore::pack_manifest_cheats_(std::span<const std::uint8_t> doc) {
    TASTY_SEAT_BODY(NegotiatedCore);
    const auto role = cores::manifest_doc_role();
    if (!role) {
        cheats_ = CheatCatalog{};
        return;
    }
    const std::unique_ptr<cores::ICheatRecords> records = role->cheats_of(infra::as_text(doc));
    cheats_ = pack_cheat_catalog(*records);
}

void NegotiatedCore::elect_defmra_(std::string_view text, const UiRequest::LoadCore& pending) {
    defmra_rel_.clear();

    if (pending.xml == XmlKind::Mra || pending.named_by == XmlKind::Mgl)
        return;
    pending_facts_ = MraFacts{};
    intern_manifest_({});
    const std::string rel = defmra_elected(text, pending);
    if (rel.empty())
        return;
    pending_facts_ = mra_facts_at(vfs_, rel);
    defmra_rel_ = rel;
    intern_manifest_(rel);
}

proto::TxSlabId NegotiatedCore::intern_saved_cfg_(
    std::string_view core_name,
    const proto::ConfStr& cs,
    const UiRequest::LoadCore& pending,
    LinkTxChannel<SeatTag::Main>& inbox
) {
    saved_status_ = {};
    const auto rel = core_cfg_rel(core_name);
    if (!rel)
        return {};
    auto image = read_exact<sizeof(proto::StatusWord::Bytes)>(vfs_, rel->view());
    const bool found = image.has_value();
    if (!found)
        image.emplace();
    const bool edited = apply_mgl_options_(cs, pending, found, *image);
    if (!found && !edited)
        return {};
    const auto id = inbox.intern(std::span<const std::uint8_t>(*image));
    if (!id)
        return {};
    saved_status_ = proto::StatusWord::from_bytes(*image);
    return *id;
}

MglFolder NegotiatedCore::mgl_folder(MglOptionsId id) const noexcept {
    TASTY_SEAT_BODY(NegotiatedCore);
    if (id.none())
        return {};
    const auto held = std::ranges::find(mgl_options_, id, &UiRequest::MglOptions::id);
    return held == mgl_options_.end() ? MglFolder{} : held->folder;
}

bool NegotiatedCore::apply_mgl_options_(
    const proto::ConfStr& cs,
    const UiRequest::LoadCore& pending,
    bool found,
    proto::StatusWord::Bytes& image
) const {
    if (pending.options.none())
        return false;
    const auto held = std::ranges::find(mgl_options_, pending.options, &UiRequest::MglOptions::id);
    if (held == mgl_options_.end())
        return false;
    const proto::ItemTable table = cs.item_table();
    proto::StatusWord word = proto::StatusWord::from_bytes(image);
    bool edited = false;
    held->list.for_each([&](const proto::MglOptionText& option) {
        if (option.only_default && found)
            return;
        const auto edit = proto::place_mgl_option(table, option);
        if (!edit)
            return;
        word = edit->over(word);
        edited = true;
    });
    if (edited)
        image = word.to_le_bytes();
    return edited;
}

}
