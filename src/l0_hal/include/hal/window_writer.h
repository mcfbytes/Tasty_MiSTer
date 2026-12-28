// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <utility>

#include "hal/reg_access.h"
#include "hal/reg_block.h"
#include "hal/reg_port.h"
#include "hal/reg_word.h"
#include "hal/register_window.h"
#include "infra/seat.h"

namespace mister::hal {

template <class Layout, class Owner>
    requires(!readable(Layout::kAccess) && writable(Layout::kAccess))
class WindowWriter final : public IRegWriter<Layout> {
    TASTY_SEAT_FROM(Owner);

public:
    explicit WindowWriter(reg::Block lease) noexcept
        : regs_(RegisterWindow<Layout>::borrow(std::move(lease))) {}

    void write(typename Layout::Reg r, RegWord w) const noexcept override {
        TASTY_SEAT_BODY(SeatOwner);
        regs_.write(r, w);
    }

private:
    RegisterWindow<Layout> regs_;
};

}
