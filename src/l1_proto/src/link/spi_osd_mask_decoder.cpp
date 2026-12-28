// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto/link/spi_osd_mask_decoder.h"

#include "hal/selected.h"
#include "proto/uio_opcodes.h"

namespace mister::proto::link {

std::optional<OsdMask> SpiOsdMaskDecoder::service(hal::ISpiTransport& link) noexcept {
    if (!active()) {
        div_ = 0;
        return std::nullopt;
    }
    if (div_ != 0) {
        --div_;
        return std::nullopt;
    }
    div_ = kPollTicks - 1;

    OsdMask m{};
    {
        hal::Selected cs(link, hal::ChipSelect::Io);
        if (auto r = link.transfer(word(UioOp::GetOsdMask)); !r) {
            errors_.add();
            return std::nullopt;
        }
        auto w = link.transfer(hal::LinkWord{0});
        if (!w) {
            errors_.add();
            return std::nullopt;
        }
        m = OsdMask::of(*w);
    }
    if (seen_ && m == mask_) {
        rearmed_ = false;
        return std::nullopt;
    }

    if (!out_.push(LinkEvent::OsdMask{.mask = m, .front_end = front_end_}))
        return std::nullopt;
    mask_ = m;
    seen_ = true;
    rearmed_ = false;
    publishes_.add();
    return m;
}

}
