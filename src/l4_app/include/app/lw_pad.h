// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "app/lw_grant_stamp.h"
#include "app/pad_grant.h"
#include "hal/register_window.h"
#include "hal/uio_reg_file.h"
#include "infra/seat.h"
#include "proto/joy_bits.h"
#include "proto/link/pad_block_decl.h"
#include "proto/link/ps2_pad_images.h"

namespace mister::app {

struct LwPad {
    TASTY_SEAT_EXEMPT(component);
    using Grant = PadGrant;
    hal::RegisterWindow<hal::UioRegFile> regs;
    proto::link::PadBlockDecl block{};
    proto::JoystickWire wire{};
    const proto::link::IPadEventImages* images = &proto::link::kPs2PadImages;
    LwGrantStamp stamp{};

    [[nodiscard]] bool keys() const noexcept {
        return block.keys() && block.key_codes == images->codes();
    }

    [[nodiscard]] Grant lend() const noexcept {
        return Grant{
            {.block = regs.lend(),
             .gen = stamp.gen(),
             .body = {.wire = wire, .keys = keys(), .images = images}}
        };
    }
};

}
