// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto/image_bracket.h"

#include <cstdint>
#include <span>

#include "infra/prelude.h"
#include "infra/seat.h"

namespace mister::proto {

Ex<ImageBracket> ImageBracket::open(
    link::Wire& wire,
    IImageSink& sink,
    WideIoIndex index,
    const SessionParams& params
) {
    ImageBracket b(sink);
    if (auto r = sink.begin(wire, index, params); !r) {
        return std::unexpected(r.error());
    }
    b.open_ = true;
    return b;
}

Ex<void> ImageBracket::send(
    link::Wire& wire,
    IImageSink& sink,
    WideIoIndex index,
    std::span<const std::uint8_t> data,
    const SessionParams& params
) {
    auto bracket = open(wire, sink, index, params);
    if (!bracket)
        return std::unexpected(bracket.error());
    const Ex<void> wrote = bracket->write(wire, data);
    const Ex<void> ended = bracket->end(wire, sink);
    return wrote ? ended : wrote;
}

ImageBracket::~ImageBracket() {
    if constexpr (kSeatChecksEnabled) {
        if (open_)
            fatal(Error{Errc::contract, ERR_SITE(), 0}, "image bracket dropped open");
    }
}

Ex<void> ImageBracket::end(link::Wire& wire, IImageSink& sink) {
    if (!open_)
        return {};
    open_ = false;
    return sink.end(wire);
}

}
