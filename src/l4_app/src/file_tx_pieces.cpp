// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/file_tx_pieces.h"
#include "infra/span_cut.h"

#include <algorithm>
#include <limits>
#include <vector>

#include "app/file_bytes.h"
#include "app/types.h"
#include "cores/progress.h"
#include "infra/path_parts.h"
#include "infra/prelude.h"
#include "proto/bit_field.h"

namespace mister::app {

namespace {

struct RestPlace {
    proto::FileSize whole{};
    proto::FileOffset offset{};

    [[nodiscard]] static RestPlace at_end(proto::FileSize whole, proto::FileOffset at) noexcept {
        return RestPlace{whole, at};
    }
};

enum Refusal : std::uint32_t { kBadTotal, kBadPath, kPastEnd };

constexpr SaveRef kNoSave{};

}

Ex<FileTxPieces> FileTxPieces::start(
    std::unique_ptr<svc::IFile> file,
    proto::FileSize total,
    proto::WideIoIndex wire_index,
    std::string_view path,
    FileTxStamp stamp,
    std::unique_ptr<cores::ILoader> loader,
    const cores::TransferRow& row
) {
    constexpr proto::FileSize kMaxOpTotal{std::numeric_limits<std::uint32_t>::max()};
    if (file == nullptr || total.empty() || total > kMaxOpTotal) {
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), kBadTotal});
    }
    FileTxPieces p(std::move(file), total, wire_index, stamp, std::move(loader), row);
    if (!p.path_.assign(path))
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), kBadPath});
    return p;
}

Ex<FileTxPieces> FileTxPieces::resume(
    std::unique_ptr<svc::IFile> file,
    proto::FileSize total,
    proto::WideIoIndex wire_index,
    std::string_view path,
    proto::FileOffset from,
    svc::Crc32 crc,
    ContentEdge edge
) {
    if (from > proto::kFileStart + total)
        return std::unexpected(Error{Errc::bad_format, ERR_SITE(), kPastEnd});
    auto p = start(std::move(file), total, wire_index, path, FileTxStamp{.edge = edge});
    if (!p)
        return p;
    p->sent_ = from;
    p->keyed_to_ = proto::kFileStart + total;
    p->crc_ = crc;
    p->pieces_ = infra::Tally{1};
    p->facts_sent_ = false;
    return p;
}

std::optional<FileTxLevel> FileTxPieces::answer_(const FileTxLevelCell& level) const noexcept {
    if (!outstanding_)
        return std::nullopt;
    const auto s = level.sample();
    if (!s)
        return std::nullopt;

    if (!s.value.answers(outstanding_->act))
        return std::nullopt;
    return s.value;
}

bool FileTxPieces::ready(
    const LinkTxChannel<SeatTag::Main>& inbox,
    const FileTxLevelCell& level
) const noexcept {
    if (cut_owed_)
        return true;
    if (outstanding_ && !answer_(level))
        return false;
    if (inbox.ring().size() + 1 >= proto::kLinkTxCapacity)
        return false;

    return !(slab_full_at_ && inbox.ring().popped() == *slab_full_at_);
}

bool FileTxPieces::stage_(const proto::FileSize piece) {
    const proto::FileSize n = piece.min(sent_.remaining_in(total_));
    std::vector<std::uint8_t> buf = n.zeroed<std::vector<std::uint8_t>>();
    if (!file_->read_exact_at(sent_, std::as_writable_bytes(std::span<std::uint8_t>(buf))))
        return false;
    if (loader_ != nullptr) {
        loader_->shape(row_, buf, sent_);
        if (sent_ + n == proto::kFileStart + total_ && !loader_->finish({}))
            return false;
    }

    if (sent_ + n > keyed_to_) {
        key_.feed(infra::affine::from(std::span<const std::uint8_t>(buf), keyed_to_ - sent_));
        keyed_to_ = sent_ + n;
    }
    staged_ = FileIntern{.bytes = std::move(buf)};
    return true;
}

FileTxPieces::Pass FileTxPieces::step(
    LinkTxChannel<SeatTag::Main>& inbox,
    const FileTxLevelCell& level,
    proto::ActKey act,
    hal::Width width
) {
    TASTY_SEAT_BODY(FileTxPieces);
    using Phase = proto::LinkOp::FileTxPhase;
    if (cut_owed_)
        return cut_(inbox);
    if (!ready(inbox, level))
        return Pass::Waiting;

    if (outstanding_) {
        const auto ans = answer_(level);
        if (!ans)
            return Pass::Waiting;
        const Outstanding o = *outstanding_;
        outstanding_.reset();
        if (ans->held_act == o.act) {
            if (loader_ != nullptr || proto::FileSize{ans->held_bytes} > o.bytes)
                return fail_(inbox);
            sent_ = o.from + proto::FileSize{ans->held_bytes};
            rewinds_.add();
        } else if (!ans->stream_served) {
            return fail_(inbox);
        }
    }

    if (!width_)
        width_ = width;

    if (!staged_ && !stage_(piece_bytes(*width_)))
        return fail_(inbox);
    const proto::FileSize n = proto::FileSize::of(std::span<const std::uint8_t>(staged_->bytes));
    const bool last = sent_ + n == proto::kFileStart + total_;
    const Phase phase = pieces_ == infra::Tally{} ? (last ? Phase::Whole : Phase::Open)
                                                  : (last ? Phase::Close : Phase::Piece);

    if (last && !facts_sent_ && loader_ != nullptr && !loader_->facts().empty()) {

        const auto sent = inbox.push_load_facts(
            loader_->facts(),
            {.image = path_.view(), .save = loader_->facts_save()}
        );
        if (!sent)
            return sent.error().code == Errc::would_block ? Pass::Waiting : fail_(inbox);
        facts_sent_ = true;
    }

    const RestPlace rest = n.empty() ? RestPlace::at_end(total_, sent_) : RestPlace{};
    const svc::Crc32 crc = last ? file_key_() : svc::Crc32{};

    staged_->ext = infra::extension(path_.view());
    staged_->path = path_.view();
    staged_->crc = crc;
    staged_->piece = {.whole = rest.whole, .offset = rest.offset};

    if (last)
        staged_->edge = stamp_.edge;

    auto id = inbox.offer_file(std::move(*staged_), last ? stamp_.save : kNoSave);
    if (!id) {
        staged_->bytes = std::move(id.error().file.bytes);
        if (id.error().why.code == Errc::would_block) {
            slab_full_at_ = inbox.ring().popped();
            return Pass::Waiting;
        }
        return fail_(inbox);
    }
    staged_.reset();

    if (last && facts_sent_)
        (void)inbox.stamp_remount(*id);
    const proto::LinkOp::FileTx op{
        .wire_index = wire_index_.fio_byte(),
        .phase = phase,
        .file = *id,
        .total = total_.file_word<std::uint32_t>(),
        .act = act
    };
    (void)inbox.push(op);
    slab_full_at_.reset();

    if (last) {
        if (loader_ != nullptr)
            loader_->landed();
        last_ = LastOp{
            .act = act,
            .from = sent_,
            .crc = crc,
            .shaped = loader_ != nullptr,
            .saved = stamp_.save.any(),
            .edge = stamp_.edge,
            .remounts_saves = facts_sent_
        };
    } else {
        outstanding_ = Outstanding{.act = act, .from = sent_, .bytes = n};
    }
    sent_ += n;
    pieces_.add();
    return last ? Pass::Done : Pass::Stepped;
}

FileTxPieces::Pass FileTxPieces::fail_(LinkTxChannel<SeatTag::Main>& inbox) {
    if (pieces_ == infra::Tally{})
        return Pass::Failed;
    cut_owed_ = true;
    return cut_(inbox);
}

FileTxPieces::Pass FileTxPieces::cut_(LinkTxChannel<SeatTag::Main>& inbox) {
    const proto::LinkOp::FileTx op{
        .wire_index = wire_index_.fio_byte(),
        .phase = proto::LinkOp::FileTxPhase::Close,
        .total = total_.file_word<std::uint32_t>()
    };
    if (!inbox.push(op))
        return Pass::Waiting;
    cut_owed_ = false;
    return Pass::Failed;
}

bool FileTxPieces::wants_pass(
    const LinkTxChannel<SeatTag::Main>& inbox,
    const FileTxLevelCell& level
) const noexcept {
    TASTY_SEAT_BODY(FileTxPieces);

    if (swap_ && swap_step_ == SwapStep::PulseOff)
        return false;
    if (swap_ || owed_end_)
        return inbox.ring().size() < proto::kLinkTxCapacity;

    if (off_link_ && *off_link_)
        return !lane_waiting_;
    return ready(inbox, level);
}

Rung::Pass FileTxPieces::step(const RungEdges& edges, IRungHost& owner) {
    TASTY_SEAT_BODY(FileTxPieces);
    if (owed_end_)
        return release_(owner.io().inbox, *owed_end_);
    if (swap_)
        return step_swap_(edges, owner);
    const Pass pass = stream_(edges, owner);
    if (held_ && (pass == Pass::Done || pass == Pass::Failed))
        return release_(owner.io().inbox, pass);
    return pass;
}

Rung::Pass FileTxPieces::step_swap_(const RungEdges& edges, IRungHost& owner) {
    OwnerIo& io = owner.io();
    const auto write = [&io](proto::BitField field, bool on) {
        return io.inbox.push(
            proto::LinkOp::WriteStatus{.field = field, .value = proto::FieldValue::flag(on)}
        );
    };
    switch (swap_step_) {
        case SwapStep::Facts: {
            const auto sent = io.inbox.push_load_facts(
                swap_->facts,
                {.image = swap_->image, .save = swap_->save},
                proto::LinkOp::LoadFacts::Mount::Now
            );
            if (!sent)
                return sent.error().code == Errc::would_block ? Pass::Waiting : Pass::Failed;
            if (swap_->reload) {
                swap_step_ = SwapStep::PulseOn;
            } else {
                swapped_ = swap_->held;
                swap_.reset();
            }
            return Pass::Stepped;
        }
        case SwapStep::PulseOn:
            if (!write(*swap_->reload, true))
                return Pass::Waiting;
            pulse_due_ = os::Deadline::in(edges.clock, swap_->pulse);
            swap_step_ = SwapStep::PulseOff;
            return Pass::Stepped;
        case SwapStep::PulseOff:
            if (!pulse_due_.expired(edges.clock) || !write(*swap_->reload, false))
                return Pass::Waiting;
            swap_step_ = SwapStep::Hold;
            return Pass::Stepped;
        case SwapStep::Hold:
            if (!write(proto::kResetField, true))
                return Pass::Waiting;
            held_ = true;
            swapped_ = swap_->held;
            swap_.reset();
            return Pass::Stepped;
    }
    return Pass::Failed;
}

Rung::Pass FileTxPieces::release_(LinkTxChannel<SeatTag::Main>& inbox, Rung::Pass end) {
    if (!inbox.push(
            proto::LinkOp::WriteStatus{
                .field = proto::kResetField,
                .value = proto::FieldValue::flag(false)
            }
        )) {
        owed_end_ = end;
        return Pass::Waiting;
    }
    owed_end_.reset();
    held_ = false;
    return end;
}

Rung::Pass FileTxPieces::stream_(const RungEdges& edges, IRungHost& owner) {

    if (!off_link_) {
        off_link_ = !resumed() && owner.io().lane.granted();
    }
    if (!*off_link_) {
        if (!ready(owner.io().inbox, edges.level))
            return Pass::Waiting;
        const proto::ActKey act = owner.next_act();
        const hal::Width width = owner.link_width();
        return step(owner.io().inbox, edges.level, act, width);
    }

    const Pass pass = step_off_link_(edges, owner);
    if (pass == Pass::Done || pass == Pass::Failed)
        off_link_dismiss_(owner.io());
    return pass;
}

std::optional<bool> FileTxPieces::off_link_answer_(const FileTxLevelCell& level) const noexcept {
    const auto s = level.sample();
    if (!s || !s.value.answers(off_act_))
        return std::nullopt;
    return s.value.stream_served;
}

void FileTxPieces::off_link_progress_(OwnerIo& io) noexcept {
    const cores::Progress now = cores::Progress::of_bytes(
        {.done = sent_ - proto::kFileStart, .total = total_}
    );
    if (now.done == bar_.done)
        return;
    bar_ = now;
    io.events.push(Event::ProgressUpdate{.progress = now}, Event::Head{ERR_SITE(), {}, kUncaused});
}

void FileTxPieces::abandon(OwnerIo& io) noexcept {
    TASTY_SEAT_BODY(FileTxPieces);
    off_link_dismiss_(io);
}

void FileTxPieces::off_link_dismiss_(OwnerIo& io) noexcept {
    if (bar_.dismisses())
        return;
    bar_ = cores::Progress{};
    io.events.push(Event::ProgressUpdate{.progress = bar_}, Event::Head{ERR_SITE(), {}, kUncaused});
}

FileTxPieces::Pass FileTxPieces::park_(OcramLaneWriter& lane, OcramLaneWriter::Wait on) noexcept {
    lane.wait(on);
    lane_waiting_ = true;
    return Pass::Waiting;
}

FileTxPieces::Pass FileTxPieces::step_off_link_(const RungEdges& edges, IRungHost& owner) {
    using Phase = proto::LinkOp::FileTxPhase;
    lane_waiting_ = false;
    const bool open = off_step_ != OffLink::Open && off_step_ != OffLink::Opening;

    if (open && owner.io().lane.lost()) {
        cut_ended_ = true;
        off_step_ = OffLink::Cut;
    }
    switch (off_step_) {
        case OffLink::Open: {
            OwnerIo& io = owner.io();
            if (io.inbox.ring().size() + 1 >= proto::kLinkTxCapacity)
                return Pass::Waiting;
            auto id = io.inbox.intern_file_path(path_.view(), total_);
            if (!id)
                return id.error().code == Errc::would_block ? Pass::Waiting : Pass::Failed;
            if (!width_)
                width_ = owner.link_width();
            off_act_ = owner.next_act();
            (void)owner.io().inbox.push(
                proto::LinkOp::FileTx{
                    .wire_index = wire_index_.fio_byte(),
                    .phase = Phase::Open,
                    .file = *id,
                    .total = total_.file_word<std::uint32_t>(),
                    .act = off_act_
                }
            );
            off_step_ = OffLink::Opening;
            return Pass::Stepped;
        }
        case OffLink::Opening: {
            const std::optional<bool> served = off_link_answer_(edges.level);
            if (!served)
                return Pass::Waiting;
            if (!*served)
                return Pass::Failed;
            pieces_.add();
            off_step_ = OffLink::Data;
            return off_link_data_(edges, owner);
        }
        case OffLink::Data:
            return off_link_data_(edges, owner);
        case OffLink::Acts:
        case OffLink::Before:
        case OffLink::Answering:
            return off_link_close_acts_(edges, owner);
        case OffLink::End: {
            OcramLaneWriter& lane = owner.io().lane;
            if (!lane.end())
                return park_(lane, OcramLaneWriter::Wait::Room);
            off_step_ = OffLink::Close;
            return Pass::Stepped;
        }
        case OffLink::Close: {
            OwnerIo& io = owner.io();
            if (!io.lane.played())
                return park_(io.lane, OcramLaneWriter::Wait::Played);

            io.lane.close_window();
            const svc::Crc32 crc = file_key_();
            auto id = io.inbox.intern_file_path(path_.view(), total_, crc, 0, stamp_.edge);
            cut_ended_ = true;
            if (!id)
                return off_link_refused_(id.error(), owner);
            const proto::ActKey act = owner.next_act();
            if (!owner.io().inbox.push(
                    proto::LinkOp::FileTx{
                        .wire_index = wire_index_.fio_byte(),
                        .phase = Phase::Close,
                        .file = *id,
                        .total = total_.file_word<std::uint32_t>(),
                        .act = act
                    }
                )) {
                return Pass::Waiting;
            }
            if (loader_ != nullptr)
                loader_->landed();
            last_ = LastOp{
                .act = act,
                .from = sent_,
                .crc = crc,
                .shaped = loader_ != nullptr,
                .saved = stamp_.save.any(),
                .edge = stamp_.edge,
                .remounts_saves = facts_sent_
            };
            return Pass::Done;
        }
        case OffLink::Cut:
            return off_link_cut_(owner);
    }
    return Pass::Failed;
}

FileTxPieces::Pass FileTxPieces::off_link_data_(const RungEdges& edges, IRungHost& owner) {
    OwnerIo& io = owner.io();
    OcramLaneWriter& lane = io.lane;

    if (!framed_) {
        if (!lane.open(edges.level.sample().value.params))
            return park_(lane, OcramLaneWriter::Wait::Room);
        framed_ = true;
    }
    if (!staged_ && sent_ == proto::kFileStart + total_) {
        off_step_ = OffLink::Acts;
        return Pass::Stepped;
    }
    if (!staged_) {
        if (!stage_(piece_bytes(*width_))) {
            off_step_ = OffLink::Cut;
            return off_link_cut_(owner);
        }
        staged_at_ = proto::kFileStart;
    }
    const std::span<const std::uint8_t> piece(staged_->bytes);
    const proto::FileSize taken = lane.data(infra::affine::from(piece, staged_at_), *width_);
    if (taken.empty())
        return park_(lane, OcramLaneWriter::Wait::Room);
    staged_at_ += taken;
    if (staged_at_ == proto::kFileStart + proto::FileSize::of(piece)) {
        sent_ += proto::FileSize::of(piece);
        staged_.reset();
        off_link_progress_(owner.io());
    }
    return Pass::Stepped;
}

FileTxPieces::Pass FileTxPieces::off_link_close_acts_(const RungEdges& edges, IRungHost& owner) {
    using Phase = proto::LinkOp::FileTxPhase;
    if (off_step_ == OffLink::Acts) {
        OwnerIo& io = owner.io();
        if (!io.lane.played())
            return park_(io.lane, OcramLaneWriter::Wait::Played);
        if (!facts_sent_ && loader_ != nullptr && !loader_->facts().empty()) {
            const auto sent = io.inbox.push_load_facts(
                loader_->facts(),
                {.image = path_.view(), .save = loader_->facts_save()}
            );
            if (!sent)
                return off_link_refused_(sent.error(), owner);
            facts_sent_ = true;
        }
        off_step_ = stamp_.any() || facts_sent_ ? OffLink::Before : OffLink::End;
        return Pass::Stepped;
    }
    if (off_step_ == OffLink::Before) {
        OwnerIo& io = owner.io();
        if (io.inbox.ring().size() + 1 >= proto::kLinkTxCapacity)
            return Pass::Waiting;
        auto id = io.inbox.intern_empty_file_with_save(
            FileIntern{.path = path_.view(), .edge = stamp_.edge},
            stamp_.save
        );
        if (!id)
            return off_link_refused_(id.error(), owner);
        if (facts_sent_)
            (void)io.inbox.stamp_remount(*id);
        off_act_ = owner.next_act();
        (void)owner.io().inbox.push(
            proto::LinkOp::FileTx{
                .wire_index = wire_index_.fio_byte(),
                .phase = Phase::BeforeClose,
                .file = *id,
                .total = total_.file_word<std::uint32_t>(),
                .act = off_act_
            }
        );
        off_step_ = OffLink::Answering;
        return Pass::Stepped;
    }
    const std::optional<bool> served = off_link_answer_(edges.level);
    if (!served)
        return Pass::Waiting;

    off_step_ = OffLink::End;
    return Pass::Stepped;
}

FileTxPieces::Pass FileTxPieces::off_link_refused_(const Error& why, IRungHost& owner) {
    if (why.code == Errc::would_block)
        return Pass::Waiting;
    off_step_ = OffLink::Cut;
    return off_link_cut_(owner);
}

FileTxPieces::Pass FileTxPieces::off_link_cut_(IRungHost& owner) {
    if (pieces_ == infra::Tally{})
        return Pass::Failed;
    OwnerIo& io = owner.io();
    OcramLaneWriter& lane = io.lane;
    if (!cut_ended_) {
        if (framed_ && !lane.end())
            return park_(lane, OcramLaneWriter::Wait::Room);
        cut_ended_ = true;
    }
    if (!lane.lost() && !lane.played())
        return park_(lane, OcramLaneWriter::Wait::Played);
    lane.close_window();
    return cut_(io.inbox);
}

}
