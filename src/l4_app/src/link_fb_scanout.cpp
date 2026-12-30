// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/link_fb_scanout.h"

#include <array>
#include <optional>

#include "app/fbuf_words.h"
#include "hal/types.h"
#include "os/types.h"
#include "proto/uio_opcodes.h"

namespace mister::app {

Ex<void> LinkFbScanout::show(const hal::FbPicture& picture) {
    TASTY_SEAT_BODY(LinkFbScanout);
    const std::optional<hal::FabricAddr> core_at = aperture_.fabric_of(picture.first_pixel);
    if (!core_at) {
        return std::unexpected(picture.first_pixel.refusal(Errc::aperture_range, ERR_SITE()));
    }
    return wire_.publish(proto::UioOp::SetFbuf, fbuf_words(picture, *core_at));
}

Ex<void> LinkFbScanout::show_core() {
    TASTY_SEAT_BODY(LinkFbScanout);
    const std::array<hal::LinkWord, 1> off{hal::LinkWord{}};
    return wire_.publish(proto::UioOp::SetFbuf, off);
}

}
