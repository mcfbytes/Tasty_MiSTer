// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/storage_entry.h"

#include "app/ui_request.h"
#include "app/ui_request_ring.h"
#include "ui/page_ask.h"
#include "ui/page_call.h"
#include "ui/page_context.h"
#include "ui/status_port.h"

namespace mister::ui {

app::StorageDevice StorageEntry::target(
    const SystemFacts& facts,
    const PageView& at
) const noexcept {
    TASTY_SEAT_BODY(StorageEntry);
    using app::StorageDevice;
    const bool stored_is_usb = at.ctx.status_port && at.ctx.status_port->services()
        ? at.ctx.status_port->services()->next_storage == StorageDevice::Usb
        : facts.storage_usb || facts.storage_sd_fallback;
    return stored_is_usb ? StorageDevice::SdCard : StorageDevice::Usb;
}

bool StorageEntry::blocked(const SystemFacts& facts, const PageView& at) const noexcept {
    TASTY_SEAT_BODY(StorageEntry);
    return target(facts, at) == app::StorageDevice::Usb && !facts.usb_mounted;
}

void StorageEntry::press(const SystemFacts& facts, PageCall& at) noexcept {
    TASTY_SEAT_BODY(StorageEntry);
    if (!push_ask(
            at.ctx.ui_requests,
            app::UiRequest::SetStorageDevice{.device = target(facts, at.view())}
        ))
        refusals_.add();
}

}
