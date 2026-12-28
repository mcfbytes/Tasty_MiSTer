// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/core.h"
#include "cores/core_adopt.h"
#include "infra/prelude.h"
#include "proto/link/core_session.h"
#include "proto/link/wire.h"
#include "proto/reset_terms.h"
#include "proto/status_bit.h"

#include <algorithm>

namespace mister::cores {

Ex<void> Core::adopt(proto::link::Wire& wire, const CoreAdopt& a) {
    if (adopted_) {
        fatal(Error{Errc::core_load, ERR_SITE(), 0}, "Core::adopt twice");
    }
    if (auto r = pre_adopt_(a.session); !r)
        return r;
    if (auto r = do_adopt(wire, a); !r)
        return r;
    adopted_ = true;
    return {};
}

void Core::retire(proto::link::Wire& wire) noexcept {
    do_retire(wire);
    declare_resets(wire, proto::ResetTerms::framework());
}

void Core::declare_resets(proto::link::Wire& wire, const proto::ResetTerms& terms) noexcept {
    wire.declare_resets(terms);
}

Ex<std::optional<proto::StatusBit>> Core::reset(const proto::ResetEdge& edge) {
    if (profile_->reset.reacts(edge)) {
        if (auto r = do_reset(); !r)
            return std::unexpected(r.error());
    }
    return profile_->reset.pulse(edge);
}

Ex<void> Core::shutdown() {
    auto flushed = flush_dirty_state_();
    auto down = do_shutdown();
    adopted_ = false;
    if (!flushed)
        return flushed;
    return down;
}

Ex<void> Core::pre_adopt_(proto::link::CoreSession& s) {
    s.set_suppress_status_wire(profile_->suppress_reset_status_write);
    return {};
}

Ex<void> Core::flush_dirty_state_() {
    return {};
}

Ex<void> Core::mount(proto::link::Wire& wire, IoIndex slot, const MountedPath& p) {
    const bool declared = std::any_of(
        profile_->slots.begin(),
        profile_->slots.end(),
        [slot](const FileSlot& fs) { return fs.index == slot && !is_load_row(fs); }
    );
    if (!declared && !profile_->slots.empty()) {
        return std::unexpected(slot.refusal(Errc::slot_range, ERR_SITE()));
    }
    return on_mount(wire, slot, p);
}

Ex<void> Core::osd_closed() {
    return on_osd_closed();
}

Ex<RowsMoved> Core::osd_opened(proto::link::Wire& wire) {
    return on_osd_opened(wire);
}

}
