// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/storage_entry.h"

#include "app/ui_request.h"
#include "app/ui_request_ring.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"
#include "ui/status_port.h"

namespace mister::ui {

void StorageEntry::bind(PageContext& ctx) noexcept {
    TASTY_SEAT_BODY(StorageEntry);
    status_ = ctx.status_port;
    asks_ = ctx.ui_requests;
}

app::StorageDevice StorageEntry::target(const SystemFacts& facts) const noexcept {
    TASTY_SEAT_BODY(StorageEntry);
    using app::StorageDevice;
    const bool stored_is_usb = status_ && status_->services()
        ? status_->services()->next_storage == StorageDevice::Usb
        : facts.storage_usb || facts.storage_sd_fallback;
    return stored_is_usb ? StorageDevice::SdCard : StorageDevice::Usb;
}

bool StorageEntry::blocked(const SystemFacts& facts) const noexcept {
    TASTY_SEAT_BODY(StorageEntry);
    return target(facts) == app::StorageDevice::Usb && !facts.usb_mounted;
}

void StorageEntry::press(const SystemFacts& facts) noexcept {
    TASTY_SEAT_BODY(StorageEntry);
    if (!push_ask(asks_, app::UiRequest::SetStorageDevice{.device = target(facts)}))
        refusals_.add();
}

}
