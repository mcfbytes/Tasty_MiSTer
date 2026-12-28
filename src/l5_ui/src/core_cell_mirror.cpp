// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/core_cell_mirror.h"

#include <iterator>
#include <string_view>

#include "app/identity_latch.h"
#include "app/session_identity.h"
#include "cores/core_folders.h"
#include "infra/ascii.h"
#include "infra/path_parts.h"
#include "proto/status_word.h"

namespace mister::ui {
namespace {

bool declares_savestate(std::string_view conf) noexcept {
    constexpr char kFieldSep = ';';
    constexpr char kCapabilitySep = ',';
    constexpr std::string_view kSaveStateToken = "SS";
    const std::size_t name_end = conf.find(kFieldSep);
    if (name_end == std::string_view::npos)
        return false;
    std::string_view caps = conf.substr(name_end + 1);
    caps = caps.substr(0, caps.find(kFieldSep));
    while (!caps.empty()) {
        const std::size_t comma = caps.find(kCapabilitySep);
        if (infra::istarts_with(caps.substr(0, comma), kSaveStateToken))
            return true;
        if (comma == std::string_view::npos)
            break;
        caps.remove_prefix(comma + 1);
    }
    return false;
}

}

bool CoreCellMirror::pending() const noexcept {
    const bool cheats = tx_digest_reader_.unread(tx_digest_cell_)
        || cheat_catalog_reader_.unread(cheat_catalog_cell_);
    return status_reader_.unread(status_cell_)
        || dip_labels_reader_.unread(dip_labels_cell_)
        || dip_choices_reader_.unread(dip_choices_cell_)
        || option_reader_.unread(option_cell_)
        || config_slot_reader_.unread(config_slot_cell_)
        || cheats;
}

void CoreCellMirror::forget() noexcept {
    conf_reader_.forget();
    status_reader_.forget();
    dip_labels_reader_.forget();
    dip_choices_reader_.forget();
    option_reader_.forget();
    config_slot_reader_.forget();
    tx_digest_reader_.forget();
    cheat_catalog_reader_.forget();
}

bool CoreCellMirror::read_conf_(Changed& out) {
    if (!conf_reader_.take_if_changed(conf_cell_, conf_scratch_))
        return false;
    conf_reparses_.add();
    conf_gen_ = conf_scratch_.gen;

    savestate_declared_ = !conf_scratch_.truncated && declares_savestate(conf_scratch_.view());
    if (conf_scratch_.truncated) {
        conf_truncations_.add();
        out.table = proto::ItemTable{};
    } else {
        auto parsed = proto::ItemTable::parse(conf_scratch_.view());
        if (parsed) {
            out.table = static_cast<proto::ItemTable&&>(*parsed);
        } else {
            conf_failures_.add();
            out.table = proto::ItemTable{};
        }
    }
    return true;
}

CoreCellMirror::Changed CoreCellMirror::sync() {
    Changed out{};
    (void)read_conf_(out);
    if (status_reader_.take_if_changed(status_cell_, status_scratch_)) {
        status_reads_.add();
        StatusView v;
        v.status = status_scratch_;
        if (set_status_words(v))
            out.repaint = true;
    }
    if (sync_dips_())
        out.repaint = true;
    if (option_reader_.take_if_changed(option_cell_, option_scratch_)) {
        out.repaint = true;
    }
    if (config_slot_reader_.take_if_changed(config_slot_cell_, config_slot_scratch_)) {
        out.repaint = true;
    }
    if (sync_cheats_(out))
        out.repaint = true;
    return out;
}

bool CoreCellMirror::sync_dips_() {
    if (dip_choices_reader_.take_if_changed(dip_choices_cell_, dip_choices_scratch_)) {
        dip_choices_pending_ = true;
    }
    if (dip_labels_reader_.take_if_changed(dip_labels_cell_, dip_table_.labels)) {
        if (dip_choices_pending_ && dip_choices_scratch_.gen == dip_table_.labels.gen) {
            dip_table_.choices = dip_choices_scratch_;
            dip_choices_pending_ = false;
        } else {
            dip_table_.choices = app::DipChoices{};
        }
        return true;
    }
    if (dip_choices_pending_ && dip_choices_scratch_.gen == dip_table_.labels.gen) {
        dip_table_.choices = dip_choices_scratch_;
        dip_choices_pending_ = false;
        return true;
    }
    return false;
}

bool CoreCellMirror::sync_cheats_(Changed& out) {
    bool repaint = false;
    const bool catalog_new = cheat_catalog_reader_.take_if_changed(
        cheat_catalog_cell_,
        cheat_catalog_scratch_
    );
    if (catalog_new) {
        if (cheat_catalog_scratch_.count != 0) {
            cheats_.take(cheat_catalog_scratch_);
            cheat_opens_.add();
        } else {
            cheats_.close();
        }
        repaint = true;
    }

    if (const auto probe = tx_digest_cell_.sample(); probe
        && probe.generation != tx_digest_reader_.seen()
        && probe.value.gen.ahead_of(conf_gen_)) {
        (void)read_conf_(out);
        if (probe.value.gen.ahead_of(conf_gen_))
            return repaint;
    }

    if (interleave_)
        interleave_->before_digest_read();
    if (tx_digest_reader_.take_if_changed(tx_digest_cell_, tx_digest_scratch_)) {
        if (tx_digest_scratch_.gen != conf_gen_)
            (void)read_conf_(out);
        if (tx_digest_scratch_.gen == conf_gen_) {
            const std::optional<app::SessionIdentity> id = identity_.copy();
            const cores::CheatLookup look = id ? id->policy().cheats : cores::CheatLookup{};
            const cores::CoreFolders folders = id ? app::folders_of(*id) : cores::CoreFolders{};
            const std::string serial = disc_serial(tx_digest_scratch_.path.view());
            if (cheats_.open(tx_digest_scratch_, folders.save.view(), look, serial)) {
                cheat_opens_.add();
            } else {
                cheat_open_failures_.add();
            }
        } else if (!catalog_new) {

            cheats_.close();
        }
        repaint = true;
    }
    return repaint;
}

std::string CoreCellMirror::disc_serial(std::string_view path) const {
    TASTY_SEAT_BODY(CoreCellMirror);
    const auto named = game_id_cell_.sample();
    if (!named)
        return {};
    app::GameId::Name leaf{};
    (void)leaf.assign(infra::basename(path));
    if (leaf.view() != named.value.file.view())
        return {};
    return std::string{named.value.serial.view()};
}

svc::Crc32 CoreCellMirror::content_crc(std::string_view path) const noexcept {
    TASTY_SEAT_BODY(CoreCellMirror);
    if (infra::basename(path) != infra::basename(tx_digest_scratch_.path.view()))
        return {};
    return tx_digest_scratch_.crc;
}

bool CoreCellMirror::set_status_words(StatusView s) noexcept {
    if (status_words_.status == s.status)
        return false;
    status_words_ = s;
    return true;
}

}
