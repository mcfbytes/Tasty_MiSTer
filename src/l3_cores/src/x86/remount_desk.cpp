// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/x86/remount_desk.h"

#include "infra/error.h"
#include "infra/prelude.h"

namespace mister::cores::x86 {

namespace {

[[nodiscard]] std::optional<X86Slot> slot_of(IdeUnit unit) noexcept {
    for (const X86Slot slot : kX86Slots) {
        const std::optional<IdeUnit> named = slot.ide();
        if (named && *named == unit)
            return slot;
    }
    return std::nullopt;
}

}

void RemountDesk::serve(IdeUnit::Channel at) noexcept {
    TASTY_SEAT_BODY(RemountDesk);
    serving_ = at;
}

void RemountDesk::served() noexcept {
    TASTY_SEAT_BODY(RemountDesk);
    serving_.reset();
}

void RemountDesk::publish_(X86Slot slot, std::string_view name) noexcept {
    if (!cell_)
        return;
    RemountAsked record{};
    record.slot = slot.block_slot();
    if (!record.path.assign(name))
        fatal(Error{Errc::contract, ERR_SITE(), 0}, "RemountDesk: a name past PathText");
    cell_->publish(record);
}

void RemountDesk::asked(
    ide::RemountTarget target,
    ide::IdeDriveSelect addressed,
    std::string_view name
) noexcept {
    TASTY_SEAT_BODY(RemountDesk);
    std::optional<X86Slot> slot{};
    switch (target) {
        case ide::RemountTarget::FloppyA:
            slot = kFloppyA;
            break;
        case ide::RemountTarget::FloppyB:
            slot = kFloppyB;
            break;
        case ide::RemountTarget::ThisDrive:
            if (serving_)
                slot = slot_of(IdeUnit{*serving_, addressed});
            break;
    }
    if (slot)
        publish_(*slot, name);
}

}
