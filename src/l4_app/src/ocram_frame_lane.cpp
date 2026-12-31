// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/ocram_frame_lane.h"

#include <cstddef>
#include <cstdint>

#include "hal/link_halves.h"
#include "infra/prelude.h"
#include "infra/seat_owner_rt.h"
#include "proto/link/frame_ticket.h"
#include "proto/link/link_sel_carriers.h"

namespace mister::app {

namespace ocram = hal::ocram;

namespace {

constexpr ocram::Words kHeaderWords{1};

constexpr ocram::Words kWidestFrame = ocram::Words::of(
    OcramFrameLane::kMaxPlays
    * (kHeaderWords.size()
       + ocram::Words::carrying_halves(OcramFrameLane::kBoundSiteWords.size()).size())
);

constexpr ocram::Words kBlockRecord = kHeaderWords
    + ocram::Words::carrying(proto::DiskAct::max_words());
constexpr ocram::Words kMostStanding = kBlockRecord + kBlockRecord + kBlockRecord + kBlockRecord;

}

bool OcramFrameLane::bind(const OcramFrameGrant& grant) noexcept {
    TASTY_SEAT_BODY(OcramFrameLane);
    unbind();
    if (!grant.granted()
        || grant.lend.desc().kind() != ocram::RingDesc::Kind::Lane
        || grant.lend.desc().words() < kWidestFrame) {
        return false;
    }
    lend_ = grant.lend;
    shape_ = grant.shape;
    captures_ = grant.captures;
    ide_frames_ = grant.ide_frames;
    return true;
}

void OcramFrameLane::unbind() noexcept {
    TASTY_SEAT_BODY(OcramFrameLane);
    abandon();
    suspended_ = false;
    drained_ = true;
    ring_.reset();
    lend_ = ocram::RingLend{};
    shape_.reset();
    captures_ = false;
    ide_frames_ = false;
}

Ex<void> OcramFrameLane::begin(proto::LinkSel sel, hal::LinkWord op) {
    TASTY_SEAT_BODY(OcramFrameLane);
    open_ = false;

    if (posted_) {
        counts_.refused.add();
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    }
    if (!lend_.lent() || suspended_ || plays_(sel).count == 0) {
        counts_.refused.add();
        return std::unexpected(op.refusal(Errc::negotiation, ERR_SITE()));
    }

    if (!ring_)
        redeem_();
    stage_.open(op);
    tag_.reset();
    sel_ = sel;
    open_ = true;
    return {};
}

Ex<void> OcramFrameLane::word(hal::LinkWord w) {
    TASTY_SEAT_BODY(OcramFrameLane);
    if (!open_)
        return std::unexpected(w.refusal(Errc::negotiation, ERR_SITE()));
    if (!stage_.push(w)) {
        open_ = false;
        counts_.refused.add();
        return std::unexpected(w.refusal(Errc::bad_format, ERR_SITE()));
    }
    return {};
}

Ex<void> OcramFrameLane::end() {
    TASTY_SEAT_BODY(OcramFrameLane);
    if (!open_)
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 0});
    open_ = false;
    issued_ = issued_.next();
    if (!publish_()) {
        posted_ = true;
        counts_.posted.add();
    }
    return {};
}

bool OcramFrameLane::ide_frames() const noexcept {
    TASTY_SEAT_BODY(OcramFrameLane);
    return ide_frames_ && lend_.lent();
}

bool OcramFrameLane::captures() const noexcept {
    TASTY_SEAT_BODY(OcramFrameLane);
    return captures_ && lend_.lent();
}

Ex<void> OcramFrameLane::capture(const proto::link::CaptureFrame& frame) {
    TASTY_SEAT_BODY(OcramFrameLane);
    const std::optional<ocram::LaneArg::Tag> tag = proto::link::lane_tag(frame.tag);

    if (!captures() || !tag || plays_(frame.select).count != 1) {
        counts_.refused.add();
        return std::unexpected(frame.opcode.refusal(Errc::negotiation, ERR_SITE()));
    }
    if (auto r = begin(frame.select, frame.opcode); !r)
        return r;
    tag_ = tag;
    const hal::LinkHalves at = frame.address.halves();
    if (auto r = word(at.low); !r)
        return r;
    if (auto r = word(at.high); !r)
        return r;
    for (proto::FioWordCount n{}; n < frame.data; n += proto::FioWordCount{1}) {
        if (auto r = word(hal::LinkWord{}); !r)
            return r;
    }
    return end();
}

void OcramFrameLane::settle() noexcept {
    TASTY_SEAT_BODY(OcramFrameLane);
    if (!ring_) {
        if (drained_ || suspended_)
            return;
        redeem_();
    }
    if (posted_) {
        if (!publish_())
            return;
        posted_ = false;
        return;
    }
    drained_ = ring_->drained();
    unplayed_ = !drained_;
    if (drained_)
        resolved_ = issued_;
}

void OcramFrameLane::abandon() noexcept {
    TASTY_SEAT_BODY(OcramFrameLane);
    if (resolved_ < issued_)
        cut_.widen(Cut{.after = resolved_, .last = issued_});
    resolved_ = issued_;
    drop_posted_();
    open_ = false;
    unplayed_ = false;
}

proto::link::FrameTicket OcramFrameLane::ticket() const noexcept {
    TASTY_SEAT_BODY(OcramFrameLane);
    return issued_;
}

proto::link::FramePlay OcramFrameLane::play_of(proto::link::FrameTicket ticket) const noexcept {
    TASTY_SEAT_BODY(OcramFrameLane);
    using proto::link::FramePlay;
    if (!ticket.names_frame() || issued_ < ticket || cut_.holds(ticket))
        return FramePlay::Abandoned;
    return ticket <= resolved_ ? FramePlay::Played : FramePlay::Waiting;
}

void OcramFrameLane::suspend() noexcept {
    TASTY_SEAT_BODY(OcramFrameLane);
    abandon();
    if (ring_)
        drained_ = ring_->drained();
    ring_.reset();
    suspended_ = true;
}

void OcramFrameLane::resume() noexcept {
    TASTY_SEAT_BODY(OcramFrameLane);
    unplayed_ = false;
    suspended_ = false;
}

std::optional<hal::LinkWord> OcramFrameLane::opcode_reply() const noexcept {
    TASTY_SEAT_BODY(OcramFrameLane);
    return std::nullopt;
}

bool OcramFrameLane::busy() const noexcept {
    TASTY_SEAT_BODY(OcramFrameLane);
    return posted_ || unplayed_;
}

bool OcramFrameLane::drained() const noexcept {
    TASTY_SEAT_BODY(OcramFrameLane);
    return drained_ && !posted_;
}

bool OcramFrameLane::takes(proto::LinkSel sel, proto::FioWordCount words) const noexcept {
    TASTY_SEAT_BODY(OcramFrameLane);
    if (!lend_.lent() || suspended_ || posted_ || words > kStageFrame)
        return false;
    if (plays_(sel).count == 0)
        return false;
    return extent_(sel, words) <= lend_.desc().words();
}

bool OcramFrameLane::has_room(proto::LinkSel sel, proto::FioWordCount words) const noexcept {
    TASTY_SEAT_BODY(OcramFrameLane);
    if (!ring_ || !takes(sel, words))
        return false;
    const ocram::Words need = extent_(sel, words);
    const ocram::Words room = ring_->room();
    return need <= room && ring_->size() - room + need <= kMostStanding;
}

ocram::Words OcramFrameLane::extent_(proto::LinkSel sel, proto::FioWordCount words) const noexcept {
    const ocram::Words record = kHeaderWords + ocram::Words::carrying(words);
    ocram::Words need{};
    for (std::size_t i = 0; i < plays_(sel).count; ++i)
        need = need + record;
    return need;
}

OcramFrameLane::Plays OcramFrameLane::plays_(proto::LinkSel sel) const noexcept {
    Plays p{};
    if (!shape_)
        return p;
    if (sel == proto::LinkSel::Osd) {
        p.add_served(*shape_, ocram::LaneArg::Sel::OsdHdmi);
        p.add_served(*shape_, ocram::LaneArg::Sel::OsdVga);
        return p;
    }
    if (const auto one = proto::link::lane_sel(sel))
        p.add_served(*shape_, *one);
    return p;
}

ocram::RecordHeader OcramFrameLane::header_(ocram::LaneArg::Sel sel) const noexcept {
    return tag_ ? stage_.header(sel, *tag_) : stage_.header(sel);
}

bool OcramFrameLane::publish_() noexcept {
    if (!ring_)
        return false;
    const Plays plays = plays_(sel_);
    ocram::Words need{};
    for (std::size_t i = 0; i < plays.count; ++i)
        need = need + header_(plays.sel[i]).extent();
    if (ring_->room() < need)
        return false;
    drained_ = false;
    for (std::size_t i = 0; i < plays.count; ++i) {
        if (!ring_->publish(header_(plays.sel[i]), stage_.payload())) {
            return false;
        }
        counts_.records.add();
    }
    unplayed_ = true;
    return true;
}

void OcramFrameLane::redeem_() noexcept {
    ring_.emplace(ocram::RingWriter<seat_owner::RT>::redeem(lend_));
    if (captures_)
        ring_->disarm_mark();
}

void OcramFrameLane::drop_posted_() noexcept {
    if (!posted_)
        return;
    posted_ = false;
    drained_ = false;
    counts_.abandoned.add();
}

}
