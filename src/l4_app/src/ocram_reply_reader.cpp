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
    if (tally_.given_up() || !lend_.lent() || !pump_.adopt(lend_.nonce()))
        return std::nullopt;

    if (!pump_.drain(lend_.nonce(), {.replies = infra::OptRef<IEvtTaker>{*this}})) {
        return std::nullopt;
    }
    last_ = last_.next();
    pump_.await(lend_.nonce(), proto::link::lane_tag(last_));
    return last_;
}

bool OcramReplyReader::take(
    const proto::link::CaptureFrame& asked,
    std::span<std::byte> into
) noexcept {
    TASTY_SEAT_BODY(OcramReplyReader);
    wanted_ = Wanted{.asked = asked, .into = into};
    matched_ = false;
    whole_ = false;
    const bool read = pump_.drain(
        lend_.nonce(),
        {.replies = infra::OptRef<IEvtTaker>{*this}, .behind = ocram::Ring::Lane}
    );
    wanted_.reset();
    pump_.await(lend_.nonce(), std::nullopt);
    const bool whole = read && whole_;
    (whole ? tally_.whole : tally_.lost).add();
    return whole;
}

EvtTake OcramReplyReader::take_record(const EvtRecord& rec, const EvtReader& ring) noexcept {
    TASTY_SEAT_BODY(OcramReplyReader);
    if (wanted_ && !matched_ && keep_(rec, ring, *wanted_)) {
        matched_ = true;

        whole_ = ring.echoed();
        return EvtTake::Taken;
    }
    tally_.stray.add();
    return EvtTake::Stray;
}

bool OcramReplyReader::keep_(
    const EvtRecord& rec,
    const EvtReader& ring,
    const Wanted& wanted
) noexcept {
    const std::optional<ocram::RecordHeader> sent = record_of(wanted.asked);
    if (!sent || !rec.header || *rec.header != ocram::RecordHeader::reply_to(*sent))
        return false;
    if (wanted.asked.data.bytes_at(hal::Width::Word) != wanted.into.size()
        || kMostReply < sent->len())
        return false;
    const std::span<const std::uint32_t> payload = ring.read_payload(
        rec,
        sent->len().prefix_of(std::span<std::uint32_t>{reply_})
    );
    std::array<hal::LinkWord, proto::link::CaptureFrame::kLead.size()> lead{};
    ocram::RecordHeader::unpack_lframe(payload, lead, wanted.into);
    return true;
}

}
