// SPDX-License-Identifier: GPL-3.0-or-later
#include "proto/link/poll_reader.h"

#include "hal/selected.h"
#include "infra/affine.h"
#include "proto/link/link.h"
#include "proto/link/link_sel_carriers.h"
#include "proto/link/poll_frame_read.h"

namespace mister::proto::link {

reactor::LinkDecoderDecl PollReader::census_row(const reactor::ILinkDecoder& impl) const noexcept {
    reactor::LinkDecoderDecl row = kHostPollRows[infra::ordinal(shape_)];
    row.impl = &impl;
    return row;
}

void PollReader::arm(bool declared, BindGeneration gen) noexcept {
    TASTY_SEAT_BODY(PollReader);
    const user_io::PollShapeRow& row = user_io::poll_row(shape_);
    if (user_io::keeps_mirror(row)) {

        for (std::uint8_t i = 0; i < row.params; ++i) {
            const proto::PollParam p = proto::PollParam::of(i);
            if (mirror_[p] != hal::LinkWord{} && push_(row.shape, p, hal::LinkWord{}))
                mirror_[p] = hal::LinkWord{};
        }
    }
    armed_ = declared;
    gen_ = gen;
}

void PollReader::service(Wire& wire) noexcept {
    TASTY_SEAT_BODY(PollReader);
    const user_io::PollShapeRow& row = user_io::poll_row(shape_);
    if (row.cadence == user_io::Cadence::Census)
        issue_(wire.port(), row);
}

void PollReader::start_beat(Wire& wire) noexcept {
    TASTY_SEAT_BODY(PollReader);
    const user_io::PollShapeRow& row = user_io::poll_row(shape_);
    if (row.cadence == user_io::Cadence::SessionStart)
        issue_(wire.port(), row);
}

void PollReader::issue_(hal::ISpiTransport& link, const user_io::PollShapeRow& row) noexcept {

    const proto::ParamSet issued = row.form == user_io::CommandForm::ParamInHighByte
        ? params_.issued_params(shape_)
        : user_io::kBareRowParams;
    for (std::uint8_t i = 0; i < row.params; ++i) {

        if (row.absent_when_held && !armed_)
            return;
        const proto::PollParam p = proto::PollParam::of(i);
        if (issued.contains(p)) {
            beat_(link, row, p);
        } else {
            mirror_[p] = hal::LinkWord{};
        }
    }
}

void PollReader::frame_beat_(
    hal::ISpiTransport& link,
    const user_io::PollShapeRow& row,
    const user_io::PollFrameShape& frame,
    proto::PollParam param
) noexcept {
    polls_.add();
    Link view{link};
    const PollFrameRead read = view.read_poll_frame(
        frame,
        std::nullopt,
        user_io::command_word(row, param)
    );
    if (read.outcome == PollFrameRead::Outcome::Faulted)
        errors_.add();
    if (read.outcome == PollFrameRead::Outcome::Held && row.absent_when_held)
        armed_ = false;
    if (read.outcome != PollFrameRead::Outcome::Taken)
        return;
    if (row.whole_frame)
        return push_frame_(row.shape, param, read.frame);
    const ReplyIndex last = infra::affine::end_of<ReplyIndex>(read.frame.kept - ReplyCount{1});

    (void)push_(row.shape, proto::PollParam{}, read.frame.replies[last]);
}

void PollReader::push_frame_(
    user_io::PollShape shape,
    proto::PollParam param,
    const user_io::PollFrame& frame
) noexcept {
    LinkEvent::PolledFrame out{.shape = shape, .param = param, .bind_gen = gen_};
    ReplyIndex at{};
    for (hal::LinkWord& w : out.words) {
        w = frame.replies[at];
        at += ReplyCount{1};
    }
    if (out_.push(out))
        pushes_.add();
    else
        declined_.add();
}

void PollReader::beat_(
    hal::ISpiTransport& link,
    const user_io::PollShapeRow& row,
    proto::PollParam param
) noexcept {
    if (row.frame)
        return frame_beat_(link, row, *row.frame, param);
    hal::LinkWord word{};
    {
        hal::Selected cs(link, chip_select(row.select));
        polls_.add();
        const auto r = link.transfer(user_io::command_word(row, param));
        if (!r) {
            errors_.add();
            return;
        }
        word = *r;
    }
    const user_io::PollReply reply{
        .word = ReplyWord::of(word),
        .mirror = ReplyWord::of(mirror_[param])
    };
    if (!user_io::guard_passes(row, reply))
        return;

    if (push_(row.shape, param, word) && user_io::keeps_mirror(row))
        mirror_[param] = word;
}

bool PollReader::push_(
    user_io::PollShape shape,
    proto::PollParam param,
    hal::LinkWord word
) noexcept {
    if (!out_.push(
            LinkEvent::PolledWord{.shape = shape, .param = param, .word = word, .bind_gen = gen_}
        )) {
        declined_.add();
        return false;
    }
    pushes_.add();
    return true;
}

}
