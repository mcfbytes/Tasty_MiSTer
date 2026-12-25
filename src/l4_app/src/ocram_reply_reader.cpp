// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/ocram_reply_reader.h"

#include <array>

#include "hal/ocram_record.h"
#include "hal/types.h"
#include "infra/prelude.h"
#include "proto/link/link_sel_carriers.h"
#include "proto/types.h"

namespace mister::app {

namespace ocram = hal::ocram;

namespace {

[[nodiscard]] std::optional<ocram::RecordHeader> record_of(
    const proto::link::CaptureFrame& asked
) noexcept {
    const std::optional<ocram::LaneArg::Sel> sel = proto::link::lane_sel(asked.select);
    const std::optional<ocram::LaneArg::Tag> tag = proto::link::lane_tag(asked.tag);
    if (!sel || !tag)
        return std::nullopt;
    const bool odd = ocram::Words::leaves_half_spare(asked.words());
    return ocram::RecordHeader::lframe(
        ocram::LaneArg::of(*sel, odd).capturing(*tag),
        ocram::Words::carrying(asked.words())
    );
}

}

std::optional<proto::CaptureTag> OcramReplyReader::open() noexcept {
    TASTY_SEAT_BODY(OcramReplyReader);
    if (tally_.given_up())
        return std::nullopt;
    if (!evt_)
        evt_.emplace(Reader::redeem(lend_));
    if (!evt_->lent())
        return std::nullopt;
    if (evt_->pending()) {
        while (evt_->next())
            tally_.stray.add();
        evt_->ack();
    }
    last_ = last_.next();
    return last_;
}

bool OcramReplyReader::take(
    const proto::link::CaptureFrame& asked,
    std::span<std::byte> into
) noexcept {
    TASTY_SEAT_BODY(OcramReplyReader);
    bool whole = false;
    if (evt_ && evt_->pending_behind(ocram::Ring::Lane)) {
        while (const std::optional<Reader::Record> rec = evt_->next()) {
            if (!whole && keep_(*rec, asked, into)) {
                whole = true;
            } else {
                tally_.stray.add();
            }
        }

        whole = whole && evt_->echoed();
        evt_->ack();
    }
    (whole ? tally_.whole : tally_.lost).add();
    return whole;
}

bool OcramReplyReader::keep_(
    const Reader::Record& rec,
    const proto::link::CaptureFrame& asked,
    std::span<std::byte> into
) noexcept {
    const std::optional<ocram::RecordHeader> sent = record_of(asked);
    if (!sent || !rec.header || *rec.header != ocram::RecordHeader::reply_to(*sent))
        return false;
    if (asked.data.bytes_at(hal::Width::Word) != into.size() || kMostReply < sent->len())
        return false;
    const std::span<const std::uint32_t> payload = evt_->read_payload(
        rec,
        sent->len().prefix_of(std::span<std::uint32_t>{reply_})
    );
    std::array<hal::LinkWord, proto::link::CaptureFrame::kLead.size()> lead{};
    ocram::RecordHeader::unpack_lframe(payload, lead, into);
    return true;
}

}
