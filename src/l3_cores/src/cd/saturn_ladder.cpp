// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/cd/saturn_ladder.h"

#include "cores/cd/saturn_ramcart.h"
#include "infra/prelude.h"
#include "proto/link_op.h"
#include "proto/ram_cart.h"
#include "proto/status_bit.h"
#include "proto/status_word.h"

namespace mister::cores::cd {
namespace {

constexpr proto::StatusBit kNoResetBit{4};

}

void SaturnLadder::enter_header_() {
    cart_ = ram_cart_of(vfs_, folders_.home.view(), SaturnProduct{games_.mounted.view()});
    rung_ = Rung::BootHeader;
}

Ex<bool> SaturnLadder::on_step(ILadderHost& host) {
    TASTY_SEAT_BODY(SaturnLadder);
    switch (rung_) {
        case Rung::Unload:

            if (mount_bounded(host, std::string_view{}) == MountState::Pending)
                return false;
            report_.same_game = false;
            report_.bios_found = false;
            rung_ = Rung::MountDisc;
            return false;

        case Rung::MountDisc: {

            games_.mounted = {};
            if (!image_path().empty()) {
                const MountState ms = mount_bounded(host, image_path());
                if (ms == MountState::Pending)
                    return false;
                report_.disc_mounted = ms == MountState::Done;
                if (report_.disc_mounted)
                    games_.mounted = mount_answer().plan.game_id;
            }
            report_.same_game = !games_.mounted.empty() && games_.mounted == games_.started;
            const proto::StatusWord status = host.status_word();
            stage_ = status.get_bit(proto::kResetBit)
                || (!report_.same_game && !status.get_bit(kNoResetBit));
            if (!stage_) {
                enter_header_();
                return false;
            }
            rung_ = Rung::Detach;
            return false;
        }

        case Rung::Detach:

            if (!order_mount_save(host, std::string_view{}, true))
                return false;
            report_.save_detached = true;
            rung_ = Rung::ResetHold;
            return false;

        case Rung::ResetHold:

            if (!hold_reset_(host))
                return false;
            if (reset_arm_) {
                enter_header_();
                return false;
            }
            rung_ = Rung::Bios;
            row_.rewind();
            return false;

        case Rung::Bios: {

            const auto at = row_.current();
            if (at) {
                auto hit = load_row(host, *at);
                if (!hit)
                    return std::unexpected(hit.error());
                if (*hit == AssetWait::Pending)
                    return false;
                row_.advance();
                if (*hit != AssetWait::Ready)
                    return false;
                report_.bios_found = true;
            } else {
                report_.bios_missing.add();
            }
            if (!report_.disc_mounted) {
                enter_header_();
                return false;
            }
            rung_ = Rung::MountSave;
            return false;
        }

        case Rung::MountSave: {

            auto m = mount_save_rung_(host);
            if (!m)
                return std::unexpected(m.error());
            if (!*m)
                return false;
            enter_header_();
            return false;
        }

        case Rung::BootHeader:

            if (!order_disc_payload(
                    host,
                    {.facts_only = reset_arm_ || !report_.disc_mounted, .ram_cart = cart_}
                ))
                return false;
            if (reset_arm_)
                games_.core_reset();
            rung_ = Rung::SaveLoad;
            return false;

        case Rung::SaveLoad:

            if (!save_loaded_(host))
                return false;
            rung_ = Rung::ResetRelease;
            return false;

        case Rung::ResetRelease:

            if (!release_reset_(host))
                return false;
            if (stage_)
                games_.started = games_.mounted;
            rung_ = Rung::Done;
            return true;

        case Rung::Done:
            return true;
    }
    return true;
}

}
