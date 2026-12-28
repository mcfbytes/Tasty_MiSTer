// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto/link/spi_image_sink.h"

#include <cstddef>
#include <utility>

#include "infra/prelude.h"
#include "proto/link/link_line.h"
#include "proto/link/wire.h"

namespace mister::proto::link {

Ex<void> SpiImageSink::begin(Wire& wire, WideIoIndex index, const SessionParams& params) {
    TASTY_SEAT_BODY(SpiImageSink);
    if (active()) {
        return std::unexpected(index.refusal(Errc::negotiation, ERR_SITE()));
    }

    if (!wire.take_window(LinkLine::Window::File)) {
        return std::unexpected(index.refusal(Errc::would_block, ERR_SITE()));
    }
    ds_.reset();
    auto s = DownloadSession::begin(wire.port(), index, params);
    note_word_(wire);
    if (!s) {
        wire.line().release(LinkLine::Window::File);
        return std::unexpected(s.error());
    }
    ds_.emplace(std::move(*s));
    return {};
}

Ex<void> SpiImageSink::write(Wire& wire, std::span<const std::uint8_t> data) {
    TASTY_SEAT_BODY(SpiImageSink);
    if (!active()) {
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 0});
    }
    return ds_->write(wire.port(), data);
}

Ex<std::size_t> SpiImageSink::write_taken(Wire& wire, std::span<const std::uint8_t> data) {
    TASTY_SEAT_BODY(SpiImageSink);
    if (!active()) {
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 0});
    }
    auto taken = ds_->write_taken(wire.port(), data);
    note_word_(wire);
    return taken;
}

Ex<void> SpiImageSink::end(Wire& wire) {
    TASTY_SEAT_BODY(SpiImageSink);
    if (!ds_) {
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 0});
    }
    auto r = ds_->end(wire.port());
    ds_.reset();
    wire.line().release(LinkLine::Window::File);
    return r;
}

void SpiImageSink::note_word_(Wire& wire) noexcept {
    wire.line().note(wire.port(), LinkLine::Word::Download);
}

}
