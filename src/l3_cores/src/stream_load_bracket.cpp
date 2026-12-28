// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/stream_load_bracket.h"

#include <algorithm>
#include <utility>

#include "cores/file_tx.h"
#include "infra/prelude.h"

namespace mister::cores {

Ex<StreamLoadBracket> StreamLoadBracket::open(
    proto::link::Wire& wire,
    IStreamLoad& core,
    proto::IImageSink& sink,
    const StreamAsk& ask,
    StreamLoadKind kind,
    std::uint32_t length
) {
    auto params = core.stream_opening(ask);
    if (!params)
        return std::unexpected(params.error());
    if (length != 0)
        params->aux = proto::AuxValue{length};
    auto b = proto::ImageBracket::open(wire, sink, proto::WideIoIndex::of(ask.index), *params);
    if (!b)
        return std::unexpected(b.error());
    return StreamLoadBracket(ask.index, kind, std::move(*b));
}

Ex<std::span<const std::uint8_t>> StreamLoadBracket::write_taken(
    proto::link::Wire& wire,
    std::span<const std::uint8_t> piece
) {
    TASTY_SEAT_BODY(StreamLoadBracket);
    if (!bracket_.active())
        return std::unexpected(index_.refusal(Errc::negotiation, ERR_SITE()));
    std::size_t taken = 0;
    while (taken < piece.size()) {
        const std::size_t n = std::min(piece.size() - taken, kFileTxChunkBytes);
        auto r = bracket_.write_taken(wire, piece.subspan(taken, n));
        if (!r)
            return std::unexpected(r.error());
        taken += *r;
        if (*r < n)
            break;
    }
    return piece.first(taken);
}

StreamLoadEnd StreamLoadBracket::close(
    proto::link::Wire& wire,
    proto::IImageSink& sink,
    proto::FileSize bytes,
    svc::Crc32 crc
) noexcept {
    TASTY_SEAT_BODY(StreamLoadBracket);

    if (!bracket_.active() || !bracket_.end(wire, sink))
        return StreamLoadEnd{.index = index_};
    return StreamLoadEnd{.index = index_, .bytes = bytes, .crc = crc, .ok = true};
}

StreamLoadEnd StreamLoadBracket::cut(proto::link::Wire& wire, proto::IImageSink& sink) noexcept {
    TASTY_SEAT_BODY(StreamLoadBracket);
    (void)bracket_.end(wire, sink);
    return StreamLoadEnd{.index = index_};
}

}
