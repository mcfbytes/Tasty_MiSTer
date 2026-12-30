// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/pcfx/pcfx_core.h"

#include "cores/cd/mount_answer.h"
#include "cores/core_adopt.h"
#include "cores/mounted_path.h"
#include "cores/pcfx/pcfx_block.h"
#include "infra/prelude.h"
#include "proto/block_geometry.h"
#include "proto/link/wire.h"
#include "svc/disc/track.h"
#include "svc/types.h"

namespace mister::cores::pcfx {

Ex<void> PcfxCore::do_adopt(proto::link::Wire&, const CoreAdopt&) {
    if (!host().discs)
        return std::unexpected(Error{Errc::not_found, ERR_SITE(), 0});
    geom_ = host().discs->geometry();
    return {};
}

Ex<MountState> PcfxCore::mount_disc(proto::link::Wire& wire, std::string_view path) {
    TASTY_SEAT_BODY(PcfxCore);
    const auto m = mount(wire, profile().staging.disc_slot, MountedPath{path, proto::FileSize{}});
    if (!m)
        return cd::mount_answer_of(m.error());
    if (path.empty())
        return MountState::Done;
    switch (refresh_disc_()) {
        case svc::disc::DiscMountState::Pending:
            return MountState::Pending;
        case svc::disc::DiscMountState::Mounted:
            return finish_mount_();
        case svc::disc::DiscMountState::Failed:
        case svc::disc::DiscMountState::Idle:
            break;
    }
    return std::unexpected(
        host().discs->mount_fault().value_or(Error{Errc::mount_failed, ERR_SITE(), 0})
    );
}

Ex<void> PcfxCore::on_mount(proto::link::Wire&, IoIndex slot, const MountedPath& p) {
    if (slot != profile().staging.disc_slot)
        return {};
    if (!host().discs)
        return std::unexpected(Error{Errc::core_load, ERR_SITE(), 0});

    if (mount_seen_ == svc::disc::DiscMountState::Mounted && image_path_.view() == p.path)
        return {};
    const infra::OptRef<const svc::disc::CuePolicy> cue{cue_};
    const svc::disc::DiscArm arm = p.path.empty()
        ? host().discs->arm_mount(svc::disc::DiscOp::Unmount, cue, {})
        : host().discs->arm_mount(svc::disc::DiscOp::Mount, cue, p.path, profile().disc_rules);
    if (arm == svc::disc::DiscArm::Declined)
        return std::unexpected(cd::mount_declined(ERR_SITE()));
    clear_mount_();
    (void)refresh_disc_();
    if (p.path.empty())
        return {};
    if (arm == svc::disc::DiscArm::Failed) {
        return std::unexpected(
            host().discs->mount_fault().value_or(Error{Errc::mount_failed, ERR_SITE(), 0})
        );
    }
    (void)image_path_.assign(p.path);
    return {};
}

void PcfxCore::clear_mount_() noexcept {
    plan_ = StagePlan{};
    image_path_.clear();
}

svc::disc::DiscMountState PcfxCore::refresh_disc_() noexcept {
    if (!host().discs)
        return svc::disc::DiscMountState::Failed;
    const svc::disc::DiscMountState st = host().discs->mount_state();
    if (st != mount_seen_) {
        mount_seen_ = st;
        geom_ = host().discs->geometry();
    }
    return st;
}

Ex<MountState> PcfxCore::finish_mount_() noexcept {
    const svc::disc::Toc& toc = geom_.toc;
    if (!geom_.mounted || toc.last.empty())
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), 0});

    plan_.disc_size_bytes = kBlockSize.image_bytes(
        absolute_lba(toc.tracks[toc.last.last_index()].end)
    );
    plan_.data_first_track = toc.tracks[svc::TrackIndex{}].type != svc::disc::TrackType::Cdda;
    return MountState::Done;
}

proto::SlotAttributes PcfxCore::attributes(proto::SlotIndex) const {
    TASTY_SEAT_BODY(PcfxCore);
    return proto::SlotAttributes{};
}

proto::BlockGeometry PcfxCore::geometry_for(
    proto::SlotIndex slot,
    proto::Lba,
    proto::BlockGeometry wire
) const {
    TASTY_SEAT_BODY(PcfxCore);
    if (slot != profile().staging.disc_slot.block_slot())
        return wire;
    return proto::BlockGeometry{.block_size = kBlockSize};
}

}
