// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/staging_core.h"

#include "cores/neogeo/neogeocd_ladder.h"
#include "infra/prelude.h"

namespace mister::cores::neogeo {

NeoGeoCdLadder::NeoGeoCdLadder(const CoreProfile& profile, const LadderContext& ctx)
    : BootLadder(profile, ctx) {
    report_.same_game = false;
    report_.bios_found = false;
}

Ex<bool> NeoGeoCdLadder::on_step(ILadderHost& host) {
    TASTY_SEAT_BODY(NeoGeoCdLadder);
    switch (rung_) {
        case Rung::Unload:

            if (mount_bounded(host, std::string_view{}) == MountState::Pending)
                return false;
            rung_ = image_path().empty() ? Rung::Reset : Rung::Walk;
            return false;

        case Rung::Walk:

            if (!walk_answered_(host))
                return false;
            rung_ = Rung::MountDisc;
            return false;

        case Rung::MountDisc: {

            const MountState ms = mount_bounded(host, image_path());
            if (ms == MountState::Pending)
                return false;
            report_.disc_mounted = ms == MountState::Done;
            rung_ = Rung::Reset;
            [[fallthrough]];
        }

        case Rung::Reset:

            if (!order_reset(host))
                return false;
            if (image_path().empty()) {
                rung_ = Rung::Done;
                return true;
            }
            rung_ = Rung::Release;
            [[fallthrough]];

        case Rung::Release:

            if (!release_reset_(host))
                return false;
            rung_ = Rung::Done;
            return true;

        case Rung::Done:
            return true;
    }
    return true;
}

bool NeoGeoCdLadder::walk_answered_(ILadderHost& host) {
    if (!walk_gen_)
        walk_gen_ = host.next_act();
    if (!walk_ordered_) {
        if (host.order_walk(profile_.staging.disc_slot, image_path(), walk_gen_)) {
            walk_ordered_ = true;
            return false;
        }
        const os::RawMonotonicClock::time_point at = now();
        if (!refused_since_)
            refused_since_ = at;
        return at - *refused_since_ >= kDiscMountBoundNs;
    }
    const MountStatus s = host.walk_status();
    return s.act == walk_gen_ && s.state != MountState::Pending;
}

}
