// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "hal/after_black.h"
#include "hal/entry_verdict.h"
#include "infra/error.h"
#include "infra/prelude.h"

namespace mister::hal {

class IBridgeSequencer {
public:
    virtual ~IBridgeSequencer() = default;

    [[nodiscard]] virtual Ex<void> pre_program() = 0;
    [[nodiscard]] virtual Ex<void> post_program(const EntryVerdict& verdict) = 0;

    [[nodiscard]] virtual bool adopt_boot_core() { return false; }

    [[nodiscard]] virtual Ex<void> request_board_reset() = 0;

    virtual void leave_for_handoff() noexcept = 0;

    virtual void serve_scanout() noexcept {}

    [[nodiscard]] virtual bool scanout_unread() const noexcept { return false; }

    virtual void blank_scanout() noexcept {}

    virtual void restore_scanout(AfterBlack) noexcept {}

protected:
    IBridgeSequencer() = default;
    IBridgeSequencer(const IBridgeSequencer&) = default;
    IBridgeSequencer& operator=(const IBridgeSequencer&) = default;
};

}
