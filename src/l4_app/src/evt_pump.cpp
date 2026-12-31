// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/evt_pump.h"

#include <utility>

#include "hal/ocram_record.h"
#include "infra/prelude.h"
#include "infra/seat_owner_io.h"

namespace mister::app {

namespace ocram = hal::ocram;

EvtPump::EvtPump(Wiring w) noexcept : Base(w.grant, w.lease, w.route), w_(std::move(w)) {}

bool EvtPump::adopt(ocram::Nonce session) noexcept {
    TASTY_SEAT_BODY(EvtPump);
    serve();
    return reader_.has_value() && session == session_;
}

bool EvtPump::open_line(ocram::Nonce session) noexcept {
    TASTY_SEAT_BODY(EvtPump);
    if (!reader_ || session != session_)
        return false;
    if (line_.held())
        return true;
    if (grant_.body.line.fd() < 0 || !lease_())
        return false;
    const bool opened = line_.open(grant_.body.line, w_.doorbells);
    release_();
    return opened;
}

bool EvtPump::rang() const noexcept {
    TASTY_SEAT_BODY(EvtPump);
    return line_.rang();
}

bool EvtPump::notices_bound() const noexcept {
    TASTY_SEAT_BODY(EvtPump);
    return reader_ && reader_->notices_bound();
}

void EvtPump::enable_line(ocram::Nonce session, bool on) noexcept {
    TASTY_SEAT_BODY(EvtPump);
    if (!reader_ || session != session_)
        return;
    reader_->enable_line(on);
    line_on_ = on;
    if (on)
        return;
    line_.close();
    unarmed_ = false;
}

void EvtPump::await(ocram::Nonce session, std::optional<ocram::LaneArg::Tag> tag) noexcept {
    TASTY_SEAT_BODY(EvtPump);
    if (reader_ && session == session_)
        awaited_ = tag;
}

bool EvtPump::drain(ocram::Nonce session, const Pass& pass) noexcept {
    TASTY_SEAT_BODY(EvtPump);
    if (!reader_ || session != session_)
        return false;
    if (!lease_())
        return false;
    line_.consume_ring(pass.rang);
    const bool owed = pass.rang || unarmed_;
    bool later = false;
    if (pass.behind ? reader_->pending_behind(*pass.behind) : reader_->pending()) {
        while (const std::optional<EvtRecord> rec = reader_->next()) {
            switch (offer_(*rec, pass.replies)) {
                case EvtTake::Taken:
                    continue;
                case EvtTake::Stray:
                    tally_.skipped.add();
                    continue;
                case EvtTake::Later:
                    reader_->put_back(*rec);
                    later = true;
                    break;
                case EvtTake::Last:
                    break;
            }
            break;
        }
    }
    reader_->ack();
    blocked_ = later;

    unarmed_ = later && owed;
    if (!later)
        line_.rearm_ring(owed);
    release_();
    return true;
}

void EvtPump::on_pause() noexcept {
    TASTY_SEAT_BODY(EvtPump);
    pause_owed_ = disk_ && disk_->holds_ring();
    if (!pause_owed_)
        Base::on_pause();
}

void EvtPump::on_resume() noexcept {
    TASTY_SEAT_BODY(EvtPump);
    if (!pause_owed_)
        return Base::on_resume();
    pause_owed_ = false;
}

void EvtPump::let_go() noexcept {
    TASTY_SEAT_BODY(EvtPump);
    if (!pause_owed_)
        return;
    pause_owed_ = false;
    Base::on_pause();
}

EvtTake EvtPump::hand_(infra::OptRef<IEvtTaker> taker, const EvtRecord& rec) noexcept {
    return taker ? taker->take_record(rec, *reader_) : EvtTake::Stray;
}

EvtTake EvtPump::offer_(const EvtRecord& rec, infra::OptRef<IEvtTaker> replies) noexcept {

    if (!rec.header)
        return hand_(replies, rec);
    using Kind = ocram::RecordHeader::Kind;
    switch (rec.header->kind()) {
        case Kind::Request:
        case Kind::Write:
        case Kind::Bind:
            return hand_(slots_, rec);
        case Kind::Status:
        case Kind::Info:
        case Kind::Upload:
        case Kind::Rumble:
            return hand_(notices_, rec);
        case Kind::Reply: {
            if (replies)
                return replies->take_record(rec, *reader_);
            const std::optional<ocram::LaneArg> arg = rec.header->reply_arg();
            return awaited_ && arg && arg->tag() == awaited_ ? EvtTake::Later : EvtTake::Stray;
        }
        case Kind::Dreq:
        case Kind::Dwseg:
            return hand_(disk_, rec);
        case Kind::Row:
        case Kind::Frame:
        case Kind::LFrame:
        case Kind::Dseg:
        case Kind::Dskip:
        case Kind::Dtake:
            break;
    }
    return EvtTake::Stray;
}

void EvtPump::prepare_hook_(const EvtGrant& g) noexcept {
    reader_.emplace(EvtReader::redeem(g.body.ring));
    session_ = g.body.ring.nonce();
}

bool EvtPump::arm_hook_(const EvtGrant& g) noexcept {
    return g.body.line.fd() < 0 || line_.open(g.body.line, w_.doorbells);
}

void EvtPump::unbind_hook_() noexcept {
    if (reader_ && line_on_)
        reader_->enable_line(false);
    line_on_ = false;
    line_.close();
    reader_.reset();
    session_ = ocram::Nonce{};
    awaited_.reset();
    unarmed_ = false;
    blocked_ = false;
}

}
