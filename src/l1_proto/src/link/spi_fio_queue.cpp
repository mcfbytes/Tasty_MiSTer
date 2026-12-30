// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto/link/spi_fio_queue.h"
#include "proto/link/spi_frame.h"

#include <algorithm>
#include <cstring>
#include <span>

#include "hal/selected.h"
#include "infra/endian.h"
#include "infra/prelude.h"
#include "proto/link/link_line.h"
#include "proto/link/upload_session.h"
#include "proto/link/wire.h"

namespace mister::proto::link {

namespace {

constexpr std::size_t kPairBytes = 2;
}

Ex<void> SpiFioQueue::Emitter::on(const FioWindow::Index& i, hal::ISpiTransport& link) noexcept {
    latched = i.index;
    SpiFrame frame{link};
    return DownloadSession::set_index(frame, latched);
}

Ex<void> SpiFioQueue::Emitter::on(const FioWindow::Open& o, hal::ISpiTransport& link) noexcept {
    auto s = DownloadSession::open(link, latched, AuxValue::of(o.address));
    if (!s)
        return std::unexpected(s.error());
    open.emplace(std::move(*s));
    return {};
}

Ex<void> SpiFioQueue::Emitter::on(const FioWindow::Data& d, hal::ISpiTransport& link) noexcept {
    if (!open)
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), d.offset});
    return open->write(link, slab.subspan(d.offset, d.len));
}

Ex<void> SpiFioQueue::Emitter::on(const FioWindow::Close&, hal::ISpiTransport& link) noexcept {
    if (!open)
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 0});
    auto r = open->end(link);
    open.reset();
    return r;
}

Ex<void> SpiFioQueue::Emitter::on(
    const FioWindow::IoCommand& c,
    hal::ISpiTransport& link
) noexcept {
    hal::Selected cs(link, hal::ChipSelect::Io);
    for (std::size_t i = 0; i < c.words; ++i) {
        const std::size_t at = c.offset + 2u * i;
        const auto w = infra::load_le<std::uint16_t>(slab.subspan(at).first<kPairBytes>());
        if (auto r = link.transfer(hal::LinkWord{w}); !r)
            return std::unexpected(r.error());
    }
    return {};
}

Ex<void> SpiFioQueue::Emitter::misrouted(const FioWindow&, hal::ISpiTransport&) noexcept {
    TASTY_SEAT_BODY(SpiFioQueue::Emitter);
    return std::unexpected(Error{Errc::bad_opcode, ERR_SITE(), 0});
}

SpiFioQueue::SpiFioQueue(std::uint32_t piece_words, infra::OptRef<IFioTenant> tenant) noexcept
    : piece_words_(tightest_round_budget_words().largest_piece(piece_words)),
      tenant_(tenant) {}

std::uint32_t SpiFioQueue::cost_(hal::Width width, const FioWindow& w) noexcept {
    Cost c{width};
    return infra::dispatch<infra::AllRouted>(w, c);
}

bool SpiFioQueue::fits(ActShape act) const noexcept {
    TASTY_SEAT_BODY(SpiFioQueue);
    const bool restarts = head_ == size_;
    const std::size_t used_windows = restarts ? 0u : size_;
    const std::size_t used_bytes = restarts ? 0u : slab_used_;
    return act.brackets.within(BracketCount{kMaxBrackets})
        && act.bytes.within(FileSize{}, FileSize{kSlabBytes - used_bytes})
        && act.windows.fits_within(WindowCount{used_windows}, WindowCount{kWindows});
}

std::size_t SpiFioQueue::piece_bytes(hal::Width width) const noexcept {
    return std::size_t{piece_words_} * hal::word_bytes(width);
}

SpiFioQueue::ActShape SpiFioQueue::shape_of(
    hal::Width width,
    std::span<const Bracket> act
) const noexcept {
    std::size_t bytes = 0;
    std::size_t windows = 0;
    for (const Bracket& b : act) {
        bytes += b.bytes.size();
        windows += bracket_windows(width, b.bytes.size());
    }
    return ActShape{
        .windows = WindowCount{windows},
        .bytes = FileSize{bytes},
        .brackets = BracketCount{act.size()}
    };
}

std::size_t SpiFioQueue::bracket_windows(hal::Width width, std::size_t bytes) const noexcept {
    return windows_for(bytes, piece_bytes(width));
}

Ex<void> SpiFioQueue::submit(hal::Width width, std::span<const Bracket> act) {
    TASTY_SEAT_BODY(SpiFioQueue);
    if (!idle()) {
        stats_.busy.add();
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    }
    return place_(width, act);
}

Ex<void> SpiFioQueue::append(hal::Width width, std::span<const Bracket> act) {
    TASTY_SEAT_BODY(SpiFioQueue);
    return place_(width, act);
}

Ex<void> SpiFioQueue::append_command(std::span<const hal::LinkWord> words) {
    TASTY_SEAT_BODY(SpiFioQueue);
    restart_if_idle_();
    const std::size_t bytes = sizeof(hal::LinkWord) * words.size();
    if (words.empty()
        || words.size() > kMaxCommandWords
        || size_ + 1u > kWindows
        || slab_used_ + bytes > kSlabBytes) {
        stats_.oversize.add();
        return std::unexpected(
            Error{Errc::slot_range, ERR_SITE(), static_cast<std::uint32_t>(words.size())}
        );
    }
    const std::size_t at = slab_used_;
    for (std::size_t i = 0; i < words.size(); ++i) {
        words[i].store_le(
            std::span<std::uint8_t, sizeof(hal::LinkWord)>(
                slab_.data() + at + sizeof(hal::LinkWord) * i,
                sizeof(hal::LinkWord)
            )
        );
    }
    slab_used_ += bytes;
    q_[size_++] = infra::make<FioWindow>(FioWindow::IoCommand{
        static_cast<std::uint16_t>(at),
        static_cast<std::uint16_t>(words.size())
    });
    return {};
}

void SpiFioQueue::restart_if_idle_() noexcept {
    if (head_ != size_)
        return;
    head_ = 0;
    size_ = 0;
    slab_used_ = 0;
}

Ex<void> SpiFioQueue::place_(hal::Width width, std::span<const Bracket> act) {
    restart_if_idle_();
    const ActShape shape = shape_of(width, act);
    if (!fits(shape)) {
        stats_.oversize.add();
        return std::unexpected(shape.bytes.refusal(Errc::slot_range, ERR_SITE()));
    }
    const std::size_t piece = piece_bytes(width);
    std::size_t at = slab_used_;
    for (const Bracket& b : act) {
        q_[size_++] = infra::make<FioWindow>(FioWindow::Index{b.index});
        q_[size_++] = infra::make<FioWindow>(FioWindow::Open{b.address.halves()});
        std::size_t off = 0;
        do {
            const std::size_t len = std::min(piece, b.bytes.size() - off);
            if (len != 0)
                std::memcpy(slab_.data() + at, b.bytes.data() + off, len);
            q_[size_++] = infra::make<FioWindow>(
                FioWindow::Data{static_cast<std::uint16_t>(at), static_cast<std::uint16_t>(len)}
            );
            at += len;
            off += len;
        } while (off < b.bytes.size());
        q_[size_++] = infra::make<FioWindow>(FioWindow::Close{});
    }
    slab_used_ = at;
    stats_.acts.add();
    return {};
}

FioWordCount SpiFioQueue::upload_words(hal::Width width, FileSize bytes) const noexcept {
    return kUploadFramingWords + FioWordCount::carrying(bytes, width);
}

Ex<FioWordCount> SpiFioQueue::upload(
    Wire& wire,
    WideIoIndex index,
    AuxValue address,
    std::span<std::uint8_t> into
) noexcept {
    TASTY_SEAT_BODY(SpiFioQueue);
    if (!idle() || !wire.line().shut()) {
        stats_.busy.add();
        return std::unexpected(index.refusal(Errc::would_block, ERR_SITE()));
    }
    hal::ISpiTransport& link = wire.port();
    auto session = UploadSession::begin(link, index, SessionParams{.aux = address});
    if (!session) {
        stats_.wire_faults.add();
        return std::unexpected(session.error());
    }
    Ex<void> r = session->read(link, into);
    const Ex<void> ended = session->end(link);
    if (r)
        r = ended;
    if (!r) {
        stats_.wire_faults.add();
        return std::unexpected(r.error());
    }
    stats_.acts.add();
    return upload_words(link.width(), FileSize{into.size()});
}

FioWordCount SpiFioQueue::drain(Wire& wire, FioWordCount budget_words) noexcept {
    TASTY_SEAT_BODY(SpiFioQueue);
    std::uint32_t used = 0;
    if (wire.line().taken())
        return FioWordCount{used};
    hal::ISpiTransport& link = wire.port();
    while (head_ != size_) {
        const FioWindow& w = q_[head_];
        const std::uint32_t c = cost_(link.width(), w);

        const FioWordCount left = infra::affine::saturating_sub(budget_words, FioWordCount{used});
        if (infra::affine::saturating_sub(FioWordCount{c}, left) != FioWordCount{})
            break;
        ++head_;
        const Ex<void> r = infra::dispatch<infra::AllRouted>(w, emit_, link);
        if (link.posted()) {
            (void)wire.line().claim(LinkLine::Window::Act);
            wire.line().note(link, LinkLine::Word::Download);
        }
        note_act_(wire.line());
        used += c;
        stats_.windows.add();
        stats_.words.add(infra::Tally{c});
        if (!r) {
            stats_.wire_faults.add();
            abandon_(wire);
            break;
        }
    }
    return FioWordCount{used};
}

FioWordCount SpiFioQueue::flush(Wire& wire) noexcept {
    TASTY_SEAT_BODY(SpiFioQueue);
    if (idle())
        return FioWordCount{};
    stats_.flushes.add();
    return drain(wire, FioWordCount{kUnbudgeted});
}

bool SpiFioQueue::take_window(Wire& wire, LinkLine::Window w) noexcept {
    TASTY_SEAT_BODY(SpiFioQueue);
    if (wire.line().taken())
        return false;
    (void)flush(wire);

    if (wire.line().core_holds())
        return false;
    return wire.line().claim(w);
}

void SpiFioQueue::note_act_(LinkLine& line) noexcept {
    if (emit_.open) {
        (void)line.claim(LinkLine::Window::Act);
    } else {
        line.release(LinkLine::Window::Act);
    }
}

void SpiFioQueue::abandon(Wire& wire) noexcept {
    TASTY_SEAT_BODY(SpiFioQueue);
    if (tenant_)
        tenant_->yield_to_reset(wire);
    abandon_(wire);
}

void SpiFioQueue::drop_queued(Wire& wire) noexcept {
    TASTY_SEAT_BODY(SpiFioQueue);
    abandon_(wire);
}

void SpiFioQueue::abandon_(Wire& wire) noexcept {
    if (head_ == size_ && !emit_.open)
        return;
    head_ = 0;
    size_ = 0;
    slab_used_ = 0;
    if (emit_.open) {
        if (auto r = emit_.open->end(wire.port()); !r)
            stats_.wire_faults.add();
        emit_.open.reset();
        note_act_(wire.line());
    }
    stats_.abandons.add();
}

void SpiFioQueue::declare_resets(const ResetTerms& terms) noexcept {
    terms_ = terms;
}

void SpiFioQueue::before_status(
    Wire& wire,
    const StatusWord& sent,
    const StatusWord& next
) noexcept {
    TASTY_SEAT_BODY(SpiFioQueue);
    if (terms_.status_trips(sent, next))
        reset_abandon_(wire);
}

void SpiFioQueue::before_buttons(Wire& wire, ConfSwitches sent, ConfSwitches next) noexcept {
    TASTY_SEAT_BODY(SpiFioQueue);
    if (terms_.buttons_trip(sent, next))
        reset_abandon_(wire);
}

void SpiFioQueue::before_reset_line(Wire& wire) noexcept {
    TASTY_SEAT_BODY(SpiFioQueue);
    reset_abandon_(wire);
}

void SpiFioQueue::reset_abandon_(Wire& wire) noexcept {
    if (tenant_)
        tenant_->yield_to_reset(wire);
    if (head_ == size_ && !emit_.open)
        return;
    stats_.resets.add();
    abandon_(wire);
}

}
