// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/pcfx/pcfx_ladder.h"

#include <utility>

#include "cores/payload_pieces.h"
#include "cores/pcfx/contents_record.h"
#include "cores/pcfx/pcfx_block.h"
#include "cores/wire_chunk.h"
#include "infra/ascii.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "svc/disc/disc_geometry.h"
#include "svc/games_home.h"

namespace mister::cores::pcfx {

std::string game_key(const DiscPlace& disc) {
    const std::string_view path = disc.path;
    const std::string_view dir = infra::dir_or_empty(path);
    if (!dir.empty() && !infra::ieq(infra::basename(dir), infra::basename(disc.home)))
        return std::string(dir);
    return std::string(path.substr(0, path.size() - infra::extension(path).size()));
}

PcfxLadder::PcfxLadder(const CoreProfile& profile, const LadderContext& ctx)
    : BootLadder(profile, ctx),
      game_(ctx.last_dir) {
    if (ctx.kind() == LadderContext::ArmKind::CoreStart) {

        game_.clear();
        if (const std::optional<SaveMountPolicy>& save = profile.staging.save)
            backup_.assign(save->start_dir);
        rung_ = Rung::BackupIndex;
        return;
    }
    if (!image_path().empty()) {
        const std::string path = svc::one_spelling(image_path(), vfs_);
        std::string key = game_key({.path = path, .home = folders_.home.view()});
        if (key != game_) {
            backup_ = key;
            next_game_ = std::move(key);
        }
    }

    report_.same_game = !new_game_();
    if (new_game_()) {
        rung_ = Rung::Quiet;
        quiet_from_ = os::Deadline::at_point(now() + kSaveQuiet);
        quiet_due_ = os::Deadline::at_point(now() + kQuietBound);
    }
}

bool PcfxLadder::send_record_(ILadderHost& host) {
    if (!pieces_) {
        svc::disc::DiscGeometry disc{};
        if (disc_ok_) {
            const std::optional<svc::disc::DiscGeometry> shape = host.disc_geometry();
            if (!shape)
                return false;
            disc = *shape;
        }
        auto run = PayloadPieces::of_bytes(
            contents_record(disc),
            {},
            {.dest = kRecordIndex, .chunk = WireChunk::single()}
        );
        if (!run) {
            failure_ = failure_.value_or(run.error());
            return true;
        }
        pieces_.emplace(std::move(*run));
    }

    const auto pass = pieces_->step(host);
    if (pass && *pass == PayloadPieces::Pass::Waiting)
        return false;
    if (!pass)
        failure_ = failure_.value_or(pass.error());
    pieces_.reset();
    return true;
}

bool PcfxLadder::ask_savestates_(ILadderHost& host) {
    if (half_ == Half::Fresh) {
        ss_gen_ = host.next_act();
        ss_due_ = os::Deadline::at_point(now() + kSaveStateHoldBound);
        half_ = host.order_savestates(image_path(), ss_gen_) ? Half::FirstOrdered : Half::Settled;
    }
    if (half_ == Half::FirstOrdered) {
        if (!host.savestates_answered().at_or_past(ss_gen_)) {
            if (!ss_due_.expired_at(now()))
                return false;
            report_.savestate_hold_expired = true;
        }
        half_ = Half::Settled;
    }
    half_ = Half::Fresh;
    return true;
}

bool PcfxLadder::order_backup_(ILadderHost& host) {
    if (const auto named = resolve_dir_save_(backup_); !named) {
        if (!order_mount_save(host, std::string_view{}, false))
            return false;
        failure_ = failure_.value_or(named.error());
        report_.save_detached = true;
        return true;
    }
    if (!prepare_save(host, save_name()))
        return false;
    if (!order_mount_save(host, save_name(), false))
        return false;
    report_.save_mounted = true;
    return true;
}

Ex<bool> PcfxLadder::finished_() {
    rung_ = Rung::Done;
    if (failure_)
        return std::unexpected(*failure_);
    return true;
}

Ex<bool> PcfxLadder::on_step(ILadderHost& host) {
    TASTY_SEAT_BODY(PcfxLadder);
    switch (rung_) {
        case Rung::Quiet:

            if (quiet_from_.expired_at(now()) && host.saves_quiet(kSaveQuiet)) {
                rung_ = Rung::Hold;
                return false;
            }
            if (quiet_due_.expired_at(now()))
                return std::unexpected(Error{Errc::timeout, ERR_SITE(), 0});
            return false;

        case Rung::Hold:
            if (hold_reset_(host))
                rung_ = Rung::MountDisc;
            return false;

        case Rung::MountDisc:
            switch (mount_bounded(host, image_path())) {
                case MountState::Pending:
                    return false;
                case MountState::Done:

                    disc_ok_ = !image_path().empty();
                    report_.disc_mounted = disc_ok_;
                    break;
                case MountState::Failed:
                    failure_ = Error{Errc::mount_failed, ERR_SITE(), 0};
                    break;
            }
            rung_ = Rung::DiscIndex;
            return false;

        case Rung::DiscIndex:
            if (order_set_index(host, WideIoIndex::of(profile_.staging.disc_slot)))
                rung_ = Rung::Announce;
            return false;

        case Rung::Announce: {
            const proto::FileSize size = disc_ok_ ? mount_answer().plan.disc_size_bytes
                                                  : proto::FileSize{};
            if (order_announce_disc(host, size))
                rung_ = Rung::Record;
            return false;
        }

        case Rung::Record:
            if (!send_record_(host))
                return false;
            if (disc_ok_) {
                rung_ = Rung::SaveStates;
                return false;
            }
            if (!new_game_())
                return finished_();
            rung_ = Rung::BackupIndex;
            return false;

        case Rung::SaveStates:
            if (!ask_savestates_(host))
                return false;
            if (!new_game_())
                return finished_();
            rung_ = Rung::BackupIndex;
            return false;

        case Rung::BackupIndex:
            if (profile_.staging.save
                && order_set_index(host, WideIoIndex::of(profile_.staging.save->slot)))
                rung_ = Rung::Backup;
            return false;

        case Rung::Backup:
            if (!order_backup_(host))
                return false;
            if (core_start_armed())
                return finished_();
            game_ = next_game_;
            rung_ = Rung::Release;
            return false;

        case Rung::Release:
            if (!release_reset_(host))
                return false;
            return finished_();

        case Rung::Done:
            return true;
    }
    return true;
}

}
