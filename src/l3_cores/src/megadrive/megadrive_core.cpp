// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/megadrive/megadrive_core.h"
#include "cores/core_adopt.h"

#include "cores/file_tx.h"
#include "cores/megadrive/megadrive_windows.h"
#include "cores/mounted_path.h"
#include "hal/selected.h"
#include "hal/spi_transport.h"
#include "infra/prelude.h"
#include "proto/link/wire.h"

namespace mister::cores::megadrive {

Ex<void> MegaDriveCore::do_adopt(proto::link::Wire&, const CoreAdopt&) {

    return {};
}

infra::OptRef<IPcmFeed> MegaDriveCore::feed() noexcept {
    return host().windows.named_feed(kMdPlusWindows[0].region.name);
}

Ex<proto::SessionParams> MegaDriveCore::stream_opening(const StreamAsk& ask) {
    TASTY_SEAT_BODY(MegaDriveCore);
    tx_.opened(ask);
    (void)path_.assign(ask.path);
    proto::SessionParams params{};
    params.ext = tx_.ext();
    return params;
}

void MegaDriveCore::stream_closed(proto::link::Wire&, const StreamLoadEnd& end) noexcept {
    TASTY_SEAT_BODY(MegaDriveCore);
    last_index_ = end.index;
    transfers_.add();
    tx_.closed(end);
    if (!end.ok)
        return;

    if (const infra::OptRef<IPcmFeed> fd = feed())
        seat_.rearm(path_.view(), *fd);
}

Ex<void> MegaDriveCore::on_mount(proto::link::Wire&, IoIndex slot, const MountedPath&) {

    return std::unexpected(slot.refusal(Errc::slot_range, ERR_SITE()));
}

void MegaDriveCore::service_pcm_tick(proto::link::Wire& wire) noexcept {
    TASTY_SEAT_BODY(MegaDriveCore);
    const infra::OptRef<IPcmFeed> fd = feed();
    if (!fd)
        return;
    seat_.tick(wire.port(), *fd);
}

}
