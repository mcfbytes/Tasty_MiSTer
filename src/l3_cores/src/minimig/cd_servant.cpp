// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/minimig/cd_servant.h"

#include <memory>
#include <utility>

#include "cores/ide/atapi_disc.h"
#include "cores/ide/atapi_toc.h"
#include "svc/types.h"

namespace mister::cores::minimig {

std::optional<CdSlot> CdServant::slot_of_(proto::DiskUnit unit) noexcept {
    if (unit == kCd32Unit)
        return CdSlot::Cd32;
    if (unit == kCdtvUnit)
        return CdSlot::Cdtv;
    return std::nullopt;
}

std::optional<CdDisc> CdServant::mount_(std::string_view path) const noexcept {
    Ex<std::unique_ptr<ide::AtapiDisc>> opened = ide::AtapiDisc::open(vfs_, path);
    if (!opened)
        return std::nullopt;
    CdDisc disc;
    const ide::AtapiToc table{(*opened)->toc()};
    const svc::TrackCount rows = table.rows();
    for (svc::TrackIndex i{}; rows.contains(i); i += svc::TrackCount{1})
        disc.tracks.push_back(table.row(i));
    disc.reader = std::move(*opened);
    return disc;
}

MountState CdServant::bind(proto::DiskUnit unit, std::string_view path) noexcept {
    TASTY_SEAT_BODY(CdServant);
    const std::optional<CdSlot> slot = slot_of_(unit);
    if (!slot)
        return MountState::Failed;
    drives_.set_active(*slot, true);
    if (path.empty()) {
        drives_.bind(*slot, std::nullopt, {});
        return MountState::Done;
    }
    std::optional<CdDisc> disc = mount_(path);
    const bool mounted = disc.has_value();
    drives_.bind(*slot, std::move(disc), mounted ? path : std::string_view{});
    return mounted ? MountState::Done : MountState::Failed;
}

proto::DiskAct CdServant::start_wide(
    const proto::user_io::PollFrame& block,
    std::span<std::byte, proto::kDiskSlotBytes> bytes
) noexcept {
    TASTY_SEAT_BODY(CdServant);
    return drives_.serve(block, bytes);
}

proto::DiskAct CdServant::resume_wide(std::span<std::byte, proto::kDiskSlotBytes> bytes) noexcept {
    TASTY_SEAT_BODY(CdServant);
    return drives_.settle(bytes);
}

void CdServant::notice(proto::DiskNotice which) noexcept {
    TASTY_SEAT_BODY(CdServant);
    switch (which) {
        case proto::DiskNotice::Reset:
            drives_.reset();
            return;
        case proto::DiskNotice::OsdShown:
            drives_.osd_opened();
            return;
        case proto::DiskNotice::Leaving:
            drives_.leaving();
            return;
        case proto::DiskNotice::Restarting:
        case proto::DiskNotice::Started:
        case proto::DiskNotice::kCount:
            return;
    }
}

void CdServant::set_speed(proto::DriveSpeed speed) noexcept {
    TASTY_SEAT_BODY(CdServant);
    drives_.set_speed(speed);
}

void CdServant::release() noexcept {
    TASTY_SEAT_BODY(CdServant);
    drives_.begin_core();
}

}
