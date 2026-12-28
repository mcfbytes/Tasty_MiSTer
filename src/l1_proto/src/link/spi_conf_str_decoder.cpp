// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto/link/spi_conf_str_decoder.h"

#include <cstdint>
#include <limits>
#include <span>

#include "hal/selected.h"
#include "infra/prelude.h"
#include "proto/uio_opcodes.h"

namespace mister::proto::link {

static_assert(CoreSession::kConfStrCap <= 0xFFFFu, "ConfStr.bytes is 16 bits");

namespace {

constexpr hal::LinkWord kTextByte{std::numeric_limits<std::uint8_t>::max()};
}

Ex<std::size_t> SpiConfStrDecoder::read_(hal::ISpiTransport& link) noexcept {
    std::size_t n = 0;
    hal::Selected cs(link, hal::ChipSelect::Io);
    if (auto r = link.transfer(word(UioOp::GetString)); !r)
        return std::unexpected(r.error());
    while (n < buf_.size()) {
        auto r = link.transfer(hal::LinkWord{0});
        if (!r)
            return std::unexpected(r.error());
        if (!r->intersects(kTextByte))
            break;
        r->store_low(std::span(buf_).subspan(n).first<1>());
        ++n;
    }
    return n;
}

void SpiConfStrDecoder::service(Wire& wire) noexcept {

    if (!active()) {
        if (pending_) {
            pending_ = false;
            lost_.add();
        }
        return;
    }

    if (pending_ && pending_gen_ != gen_) {
        pending_ = false;
        lost_.add();
    }
    if (!pending_) {
        const auto n = read_(wire.port());
        if (!n) {
            (void)session_.accept_conf_str(wire, std::unexpected(n.error()));
            refuse_(n.error().code);
            return;
        }
        reads_.add();
        pending_len_ = *n;
        pending_gen_ = gen_;
        pending_ = true;
    }
    deliver_(wire);
}

void SpiConfStrDecoder::refuse_(Errc code) noexcept {
    if (!out_.push(
            LinkEvent::ConfStr{
                .read = LinkEvent::ConfStrRead::Refused,
                .bind_gen = gen_,
                .err = code
            }
        ))
        lost_.add();
}

void SpiConfStrDecoder::deliver_(Wire& wire) noexcept {
    constexpr std::size_t kChunk = ILinkRouter::kChunkBytes;
    const std::size_t n = pending_len_;
    const std::uint16_t chunks = n == 0 ? 0 : (n <= kChunk ? 1 : 2);
    const std::size_t c0 = n <= kChunk ? n : kChunk;
    const std::span<const std::uint8_t> body(buf_);

    LinkEvent::ConfStr cs{
        .chunks = static_cast<std::uint8_t>(chunks),
        .read = n == buf_.size() ? LinkEvent::ConfStrRead::Truncated
                                 : LinkEvent::ConfStrRead::Whole,
        .bind_gen = gen_,
        .bytes = static_cast<std::uint16_t>(n)
    };

    if (!out_.can_intern<LinkEvent::ConfStr>(c0, chunks)) {
        intern_refusals_.add();
        return;
    }
    if (chunks != 0) {
        const auto id0 = out_.intern<LinkEvent::ConfStr>(body.first(c0));
        if (!id0) {
            pending_ = false;
            lost_.add();
            return;
        }
        cs.chunk0 = *id0;
        if (chunks == 2) {
            const auto id1 = out_.intern<LinkEvent::ConfStr>(body.subspan(c0, n - c0));
            if (!id1) {
                pending_ = false;
                lost_.add();
                return;
            }
            cs.chunk1 = *id1;
        }
    }
    if (!out_.push(cs)) {
        pending_ = false;
        lost_.add();
        return;
    }

    pending_ = false;
    if (const auto a = session_.accept_conf_str(wire, body.first(n)); !a)
        accept_refusals_.add();
}

}
