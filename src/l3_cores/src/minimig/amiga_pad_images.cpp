// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/minimig/amiga_pad_images.h"

#include "cores/minimig/amiga_key_code.h"
#include "cores/minimig/amiga_keyboard.h"
#include "proto/link/pad_key_image.h"
#include "proto/link/pad_mouse_stores.h"

namespace mister::cores::minimig {

std::optional<proto::link::PadEvent> AmigaPadImages::of(const proto::Ps2Frame& f) const noexcept {
    using proto::link::PadEvent;
    if (const std::optional<AmigaKeyCode> code = AmigaKeyCode::of_frame(f))
        return PadEvent::of_key(proto::link::PadKeyImage::of_word(code->store_word()));
    if (const std::optional<AmigaMouseReport> report = AmigaMouseReport::of_frame(f))
        return PadEvent::of_mouse(proto::link::PadMouseStores::of_words(report->store_words()));
    return std::nullopt;
}

}
