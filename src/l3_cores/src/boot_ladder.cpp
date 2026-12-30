// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/boot_ladder.h"

#include "cores/staging_core.h"

#include <algorithm>
#include <cstddef>
#include <utility>
#include <variant>

#include "cores/disc_folder_rule.h"
#include "cores/file_tx.h"
#include "cores/former_save.h"
#include "infra/ascii.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "svc/card_dirs.h"
#include "svc/file.h"
#include "svc/games_home.h"

namespace mister::cores {
namespace {

std::string strip_disc_word(std::string path, std::span<const std::string_view> words) {
    std::size_t hit = std::string::npos;
    std::size_t len = 0;
    for (std::string_view w : words) {
        if (w.empty())
            continue;
        for (int form = 0; form < 3 && hit == std::string::npos; ++form) {
            std::string cand(w);
            if (form == 1) {
                cand[0] = infra::ascii_upper(cand[0]);
            } else if (form == 2) {
                for (char& c : cand)
                    c = infra::ascii_upper(c);
            }
            hit = path.find(cand);
        }
        if (hit != std::string::npos) {
            len = w.size();
            break;
        }
    }
    if (hit == std::string::npos)
        return path;

    auto p1 = static_cast<std::ptrdiff_t>(hit);
    std::size_t p2 = hit + len;
    if (p1 > 0 && path[static_cast<std::size_t>(--p1)] == '(')
        --p1;
    if (p1 > 0 && path[static_cast<std::size_t>(--p1)] == ' ')
        --p1;

    auto at = [&](std::size_t i) {
        return i < path.size() ? path[i] : '\0';
    };
    if (at(p2) == ' ')
        ++p2;
    const char c = at(p2);
    const bool hex = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f') || (c >= 'A' && c <= 'F');
    if (!hex)
        return path;
    ++p2;
    if (at(p2) == ')')
        ++p2;
    ++p1;
    path.erase(static_cast<std::size_t>(p1), p2 - static_cast<std::size_t>(p1));
    return path;
}

}

BootLadder::BootLadder(const CoreProfile& profile, const LadderContext& ctx)
    : profile_(profile),
      folders_(ctx.folders.or_of(profile)),
      vfs_(ctx.vfs),
      card_(ctx.vfs),
      clock_(ctx.clock) {
    switch (ctx.kind()) {
        case LadderContext::ArmKind::CoreStart: {
            const auto& start = std::get<LadderContext::CoreStartArm>(ctx.arm);
            core_start_ = true;
            index0_taken_ = start.index0_taken;
            start_rows_ = profile.start_assets;
            break;
        }
        case LadderContext::ArmKind::Mount: {
            const auto& mount = std::get<LadderContext::MountArm>(ctx.arm);
            image_.assign(mount.image);
            restart_ = mount.restart;
            image_dir_.assign(infra::dir_or_self(mount.image));

            report_.same_game = DiscFolderRule::in_tree(vfs_, ctx.last_dir, mount.image);

            report_.bios_found = report_.same_game;
            break;
        }
        case LadderContext::ArmKind::Reset:
        case LadderContext::ArmKind::Restore:
            break;
        case LadderContext::ArmKind::kCount:
            break;
    }
}

bool BootLadder::withheld_by_folder_() const {
    return restart_ == DiscRestart::ByFolder && !DiscFolderRule::declined(vfs_, image_dir_);
}

Ex<bool> BootLadder::step(ILadderHost& host) {
    if (done())
        return finish_acts_(host);
    report_.rungs.add();

    while (start_row_ < start_rows_.size()
           && !start_row_sends(start_rows_[start_row_], index0_taken_))
        ++start_row_;
    if (start_row_ < start_rows_.size())
        return step_start_row_(host);
    if (core_start_ && !steps_at_core_start())
        return finish_acts_(host);
    auto r = on_step(host);
    if (!r) {

        if (reset_held_())
            (void)release_reset_(host);
        return r;
    }
    if (!*r)
        return r;
    return finish_acts_(host);
}

Ex<bool> BootLadder::step_start_row_(ILadderHost& host) {
    auto w = load_row(host, start_rows_[start_row_]);

    if (!w && w.error().code == Errc::would_block)
        return false;
    if (!w)
        return std::unexpected(w.error());
    if (*w != AssetWait::Pending)
        ++start_row_;
    return false;
}

bool BootLadder::finish_acts_(ILadderHost& host) {
    if (cheats_ordered_)
        return true;
    const CheatLookup& cl = profile_.host.cheats;
    const bool owed = report_.disc_mounted
        && !image_.empty()
        && cl.reset_on_mount
        && (!report_.same_game || cl.reset_on_remount);
    if (owed) {

        if (const auto id = host.intern_path(image_, proto::FileSize{})) {
            if (!host.order(
                    proto::LinkOp::StageCheats{.path = *id, .same_game = report_.same_game}
                )) {
                return false;
            }
        }
    }
    cheats_ordered_ = true;
    return true;
}

os::RawMonotonicClock::time_point BootLadder::now() const {
    return clock_.now();
}

std::optional<std::string> BootLadder::resolve_row(const BootAsset& row) const {
    std::string cand;
    switch (row.anchor) {
        case AssetAnchor::CoreHome: {
            const std::string_view home = row.subdir.empty() ? folders_.home.view() : row.subdir;
            return vfs_.find_in({.dir = svc::find_games_dir(home, vfs_), .name = row.name});
        }
        case AssetAnchor::ImageDir:

            if (image_.empty())
                return std::nullopt;
            if (image_.find('/') == std::string::npos)
                return std::nullopt;
            cand.assign(infra::dir_or_self(image_));
            cand += '/';
            cand.append(row.name);
            return cand;
        case AssetAnchor::ImageParentDir:

            if (image_dir_.find('/') == std::string::npos)
                return std::nullopt;
            cand.assign(infra::dir_or_self(image_dir_));
            cand += '/';
            cand.append(row.name);
            return cand;
    }
    return std::nullopt;
}

Ex<AssetWait> BootLadder::load_row(ILadderHost& host, const BootAsset& row) {
    if (!pieces_) {
        if (load_path_.empty()) {
            auto p = resolve_row(row);
            if (!p)
                return AssetWait::Miss;
            (void)load_path_.assign(*p);
        }
        auto f = vfs_.open(load_path_.view(), svc::OpenMode::ReadWhole);
        const auto sz = f ? (*f)->size() : Ex<svc::FileSize>{std::unexpected(f.error())};

        if (!sz || !row.accepts(*sz)) {
            load_path_.clear();
            return AssetWait::Miss;
        }
        auto p = PayloadPieces::of_file(
            std::move(*f),
            *sz,
            infra::extension(load_path_.view()),
            {.dest = row.dest, .chunk = WireChunk::of(kFileTxChunkBytes), .progress = true}
        );
        if (!p)
            return std::unexpected(p.error());
        pieces_.emplace(std::move(*p));
    }
    return step_pieces_(host);
}

Ex<AssetWait> BootLadder::step_pieces_(ILadderHost& host) {
    auto pass = pieces_->step(host);
    if (!pass) {
        const proto::FileSize sent = pieces_->sent();
        pieces_.reset();

        if (sent.empty() && pass.error().code == Errc::negotiation) {
            report_.asset_refusals.add();
            (void)refused_path_.assign(load_path_.view());
            refusal_ = pass.error();
        }
        load_path_.clear();

        if (sent.empty())
            return AssetWait::Miss;
        return std::unexpected(pass.error());
    }
    if (*pass == PayloadPieces::Pass::Waiting)
        return AssetWait::Pending;
    const proto::FileSize size = pieces_->size();
    pieces_.reset();
    load_path_.clear();
    report_.bytes_downloaded += size;
    report_.assets_loaded.add();
    return AssetWait::Ready;
}

bool BootLadder::group_gates(BootGroup group) const {
    for (const BootAsset& row : profile_.boot_assets) {
        if (row.group == group)
            return row.group_required;
    }
    return false;
}

Ex<std::string> BootLadder::save_in_folder_(
    std::string_view leaf,
    std::span<const std::string_view> disc_words
) {
    const std::string_view folder = folders_.save.view();
    if (auto r = card_.ensure_dir(svc::card_rel({svc::kSavesDir, folder})); !r)
        return std::unexpected(r.error());
    const auto spelt = [&](std::string_view in) {
        return strip_disc_word(svc::card_rel({svc::kSavesDir, in, leaf}), disc_words);
    };
    SavePlaces at{.stock = spelt(folder), .former = {}};
    if (!folders_.former.empty())
        at.former = spelt(folders_.former.view());
    return save_to_mount(std::move(at), vfs_, card_);
}

Ex<std::string> BootLadder::save_path_for(std::string_view image) {
    const std::optional<SaveMountPolicy>& save = profile_.staging.save;
    return save_in_folder_(
        std::string(infra::stem(image)) + ".sav",
        save ? save->disc_words : std::span<const std::string_view>{}
    );
}

Ex<std::string> BootLadder::dir_save_path_for(std::string_view dir) {
    return save_in_folder_(std::string(infra::basename(dir)) + ".sav", {});
}

Ex<void> BootLadder::resolve_save_() {
    if (!save_path_.empty())
        return {};
    auto sp = save_path_for(image_);
    if (!sp)
        return std::unexpected(sp.error());
    save_path_ = std::move(*sp);
    return {};
}

Ex<void> BootLadder::resolve_dir_save_(std::string_view dir) {
    if (!save_path_.empty())
        return {};
    auto sp = dir_save_path_for(dir);
    if (!sp)
        return std::unexpected(sp.error());
    save_path_ = std::move(*sp);
    return {};
}

Ex<bool> BootLadder::prepare_save_once_(ILadderHost& host) {
    if (save_ready_)
        return true;
    if (auto r = resolve_save_(); !r)
        return std::unexpected(r.error());
    if (!prepare_save(host, save_path_))
        return false;
    save_ready_ = true;
    return true;
}

Ex<bool> BootLadder::mount_save_rung_(ILadderHost& host) {
    if (auto r = resolve_save_(); !r)
        return std::unexpected(r.error());
    if (!prepare_save(host, save_path_))
        return false;
    if (!order_mount_save(host, save_path_, true))
        return false;
    report_.save_mounted = true;
    return true;
}

MountState BootLadder::mount_bounded(ILadderHost& host, std::string_view path) {
    return mount_slot_bounded(host, profile_.staging.disc_slot.block_slot(), path);
}

MountState BootLadder::mount_slot_bounded(
    ILadderHost& host,
    proto::SlotIndex slot,
    std::string_view path
) {
    if (!mount_gen_) {
        proto::FileId id{};
        if (!path.empty()) {
            auto r = host.intern_path(path, proto::FileSize{});
            if (!r)
                return MountState::Failed;
            id = *r;
        }
        const proto::ActKey g = host.next_act();

        if (!host.order(
                proto::LinkOp::StageMount{
                    .slot = slot,
                    .same_game = report_.same_game,
                    .path = id,
                    .act_gen = g
                }
            )) {
            return MountState::Pending;
        }
        mount_gen_ = g;
        mount_due_ = os::Deadline::at_point(now() + kDiscMountBoundNs);
        return MountState::Pending;
    }
    const MountStatus s = host.mount_status();
    if (s.act == mount_gen_ && s.state != MountState::Pending) {
        mount_answer_ = s;
        mount_gen_ = {};
        mount_due_ = os::Deadline::immediate();
        if (s.state == MountState::Done && !s.plan.game_id.empty() && !path.empty())
            host.game_identified(path, s.plan.game_id);
        return s.state;
    }

    if (mount_due_.expired_at(now())) {
        mount_gen_ = {};
        mount_due_ = os::Deadline::immediate();
        return MountState::Failed;
    }
    return MountState::Pending;
}

bool BootLadder::prepare_save(ILadderHost& host, std::string_view path) {
    const std::optional<SaveMountPolicy>& save = profile_.staging.save;
    if (!save)
        return false;
    if (!save_gen_) {
        auto id = host.intern_path(path, proto::FileSize{});
        if (!id)
            return false;
        const proto::ActKey g = host.next_act();
        if (!host.order(
                proto::LinkOp::AttachSave{.slot = save->slot.block_slot(), .path = *id, .act = g}
            )) {
            return false;
        }
        save_gen_ = g;
        return false;
    }
    const SaveExtent e = host.save_extent();
    if (e.act != save_gen_)
        return false;
    if (!e.answer)
        return false;
    if (e.answer == SaveVerdict::Declined) {

        save_gen_ = {};
        return false;
    }
    save_size_ = e.size_bytes;
    save_exists_ = e.exists;
    save_gen_ = {};
    return true;
}

bool BootLadder::order_mount_save(ILadderHost& host, std::string_view path, bool bracketed) {
    const std::optional<SaveMountPolicy>& save = profile_.staging.save;
    if (!save)
        return false;
    proto::LinkOp::BindSlot op{.slot = save->slot.block_slot(), .bracketed = bracketed};
    if (path.empty()) {

        op.bind = proto::LinkOp::SlotBind::Unmount;
        return host.order(op);
    }

    const bool pre = save_size_ == proto::FileSize{} && (!save_exists_ || save->pre_on_empty);
    const proto::FileSize size = pre ? save->pre_bytes : save_size_;
    auto id = host.intern_path(path, size);
    if (!id)
        return false;
    op.bind = proto::LinkOp::SlotBind::Mount;
    op.path = *id;
    if (save->load_bytes.empty())
        return host.order(op);
    op.act_gen = host.next_act();
    if (!host.order(op))
        return false;
    save_load_gen_ = op.act_gen;
    save_load_due_ = os::Deadline::at_point(now() + kSaveLoadBound);
    return true;
}

bool BootLadder::save_loaded_(ILadderHost& host) {
    if (!save_load_gen_)
        return true;
    const SaveLoad load = host.save_load();
    const bool answered = load.act == save_load_gen_ && load.answer;
    if (!answered) {
        if (!save_load_due_.expired_at(now()))
            return false;
        report_.save_load_expired = true;
    }
    save_load_gen_ = {};
    return true;
}

bool BootLadder::order_announce_disc(ILadderHost& host, proto::FileSize size_bytes) {
    proto::LinkOp::BindSlot op{
        .slot = profile_.staging.disc_slot.block_slot(),
        .bind = proto::LinkOp::SlotBind::MountCd
    };
    if (size_bytes != proto::FileSize{}) {
        auto id = host.intern_path(image_, size_bytes);
        if (!id)
            return false;
        op.path = *id;
    }
    return host.order(op);
}

bool BootLadder::order_notify_mount(ILadderHost& host, bool loaded) {
    return host.order(
        proto::LinkOp::AnnounceMount{
            .slot = profile_.staging.disc_slot.block_slot(),
            .loaded = loaded
        }
    );
}

bool BootLadder::order_status_bit0(ILadderHost& host, bool asserted) {
    return host.order(
        proto::LinkOp::WriteStatus{
            .field = proto::kResetField,
            .value = proto::FieldValue::flag(asserted)
        }
    );
}

bool BootLadder::hold_reset_(ILadderHost& host) {
    if (bit0_asserted_)
        return true;
    if (!order_status_bit0(host, true))
        return false;
    bit0_asserted_ = true;
    reset_hold_ = now();
    return true;
}

bool BootLadder::release_reset_(ILadderHost& host) {
    if (!order_status_bit0(host, false))
        return false;
    bit0_asserted_ = false;
    return true;
}

bool BootLadder::pulse_reset_(ILadderHost& host, std::chrono::microseconds pulse) {
    if (!bit0_asserted_)
        return true;
    if (now() - reset_hold_ < pulse)
        return false;
    return release_reset_(host);
}

bool BootLadder::order_reset(ILadderHost& host) {
    return host.order(proto::LinkOp::StageReset{});
}

bool BootLadder::order_disc_payload(
    ILadderHost& host,
    const proto::LinkOp::StageDiscPayload& facts
) {
    return host.order(facts);
}

bool BootLadder::order_set_index(ILadderHost& host, WideIoIndex dest) {
    return host.order(proto::LinkOp::SetWideIndex{.dest = dest});
}

bool BootLadder::order_register_write(
    ILadderHost& host,
    proto::UioOp opcode,
    const proto::MailboxWords& words
) {
    return host.order(
        proto::LinkOp::MailboxWrite{
            .opcode = opcode,
            .poll = proto::MailboxPoll::Keep,
            .words = words
        }
    );
}

Ex<bool> BootLadder::order_bind_mount(
    ILadderHost& host,
    proto::IoIndex slot,
    std::string_view image
) {
    proto::LinkOp::BindMount op{.index = slot, .perform = true};
    if (!image.empty()) {
        proto::FileSize size{};
        if (auto f = vfs_.open(image, svc::OpenMode::ReadWhole)) {
            if (auto sz = (*f)->size())
                size = *sz;
        }
        auto id = host.intern_path(image, size);
        if (!id) {
            if (id.error().code == Errc::would_block)
                return false;
            return std::unexpected(id.error());
        }
        op.image = *id;
    }
    return host.order(op);
}

}
