// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/info_decoder.h"

#include <utility>

#include "hal/types.h"
#include "proto/user_io/poll_shape.h"

namespace mister::app {

static_assert(
    proto::user_io::poll_row(proto::user_io::PollShape::InfoPoll).mask == proto::ReplyMask{0x00FF},
    "the info index is the reply's low byte"
);

std::string_view InfoDecoder::decode(const proto::LinkEvent::PolledWord& w) {
    TASTY_SEAT_BODY(InfoDecoder);
    refresh_();
    switch (w.shape) {
        case proto::user_io::PollShape::InfoPoll:
            return info_text_(w);
        case proto::user_io::PollShape::RumblePoll:
        case proto::user_io::PollShape::F12ModPoll:
        case proto::user_io::PollShape::KbdController:
        case proto::user_io::PollShape::WheelForcePoll:
        case proto::user_io::PollShape::ChangeCounter:
        case proto::user_io::PollShape::kCount:
            break;
    }
    unmapped_.add();
    return {};
}

std::string_view InfoDecoder::decode(const InfoNotice& n) {
    TASTY_SEAT_BODY(InfoDecoder);
    refresh_();
    return judged_(n.info, n.bind_gen);
}

void InfoDecoder::refresh_() {
    if (!reader_.take_if_changed(cell_, scratch_))
        return;
    gen_ = scratch_.gen;
    table_ = proto::ItemTable{};
    row_.reset();
    if (scratch_.truncated)
        return;

    auto parsed = proto::ItemTable::parse(scratch_.view());
    if (!parsed)
        return;
    table_ = std::move(*parsed);
    row_ = table_.info_row();
}

std::string_view InfoDecoder::info_text_(const proto::LinkEvent::PolledWord& w) {
    const hal::ocram::InfoArg info = hal::ocram::InfoArg::of(
        w.word.masked(proto::user_io::poll_row(w.shape).mask.wire_word()).low_byte()
    );
    return judged_(info, w.bind_gen);
}

std::string_view InfoDecoder::judged_(hal::ocram::InfoArg info, proto::BindGeneration gen) {
    if (info == hal::ocram::InfoArg{})
        return {};
    if (gen != gen_) {
        stale_.add();
        return {};
    }
    return text_for_(info);
}

std::string_view InfoDecoder::text_for_(hal::ocram::InfoArg info) {
    if (info == hal::ocram::InfoArg{})
        return {};
    const auto rows = table_.table();
    const std::string_view text = row_.has_value() ? table_.subfield(rows[*row_], info.byte())
                                                   : std::string_view{};
    if (text.empty()) {
        unmapped_.add();
        return {};
    }
    decoded_.add();
    return text;
}

}
