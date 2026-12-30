// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/mac/mac_cd_transport.h"

#include "infra/prelude.h"

namespace mister::cores::mac {

namespace {

constexpr proto::BlockCount kPlayStep{1};
constexpr proto::BlockCount kScanStep{8};

}

void MacCdTransport::reset() noexcept {
    TASTY_SEAT_BODY(MacCdTransport);
    audio_ = MacCdAudio::Idle;
    scan_ = Scan::None;
    head_ = {};
    stop_ = {};
    fetch_ = {};
    ports_ = {};
    flush_ = {};
}

void MacCdTransport::load(const MacCdToc& toc) noexcept {
    TASTY_SEAT_BODY(MacCdTransport);
    toc_ = toc;
    halt();
}

void MacCdTransport::unload() noexcept {
    TASTY_SEAT_BODY(MacCdTransport);
    toc_.reset();
    halt();
}

void MacCdTransport::halt() noexcept {
    TASTY_SEAT_BODY(MacCdTransport);
    audio_ = MacCdAudio::Idle;
    scan_ = Scan::None;
}

CdAddress MacCdTransport::lead_out_() const noexcept {
    return toc_ ? toc_->lead_out : CdAddress{};
}

MacCdTransport::Range MacCdTransport::tracks_(
    svc::TrackIndex first,
    svc::TrackIndex after
) const noexcept {
    if (!toc_)
        return {};
    return Range{.first = toc_->row(first).start, .after = toc_->boundary(after)};
}

void MacCdTransport::seek_(CdAddress at) noexcept {
    head_ = at;
    fetch_ = at;
    flush_ = flush_.next();
}

void MacCdTransport::keep_stop_ahead_() noexcept {
    if (stop_ <= head_)
        stop_ = lead_out_();
}

void MacCdTransport::play_(Range range) noexcept {
    seek_(range.first);
    if (range.first == range.after)
        return;
    stop_ = range.after;
    audio_ = range.first < range.after ? MacCdAudio::Playing : MacCdAudio::Idle;
}

void MacCdTransport::scan_from_(const MacCdCdb& cdb) noexcept {
    switch (cdb.form()) {
        case MacCdCdb::Form::Block:
            seek_(cdb.block_address());
            break;
        case MacCdCdb::Form::Msf:
            seek_(cdb.msf_address());
            break;
        case MacCdCdb::Form::Track:
        case MacCdCdb::Form::None:
            seek_(head_);
            break;
    }
    scan_ = cdb.flagged() ? Scan::Reverse : Scan::Forward;
    if (scan_ == Scan::Forward)
        keep_stop_ahead_();
    audio_ = MacCdAudio::Playing;
}

void MacCdTransport::sony_(const MacCdCdb& cdb) noexcept {
    const MacCdPlayOp op = cdb.op();
    const bool by_track = cdb.form() == MacCdCdb::Form::Track;
    Range at{};
    if (by_track) {
        const std::optional<svc::TrackNumber> track = cdb.sony_track();
        if (!track) {
            if (op != MacCdPlayOp::SonyStop)
                audio_ = MacCdAudio::Idle;
            return;
        }
        at = tracks_(track->index(), track->index() + svc::TrackCount{1});
    } else {
        at.first = cdb.form() == MacCdCdb::Form::Msf ? cdb.sony_msf() : cdb.block_address();
    }

    if (op == MacCdPlayOp::SonyStop) {
        stop_ = by_track ? at.after : at.first;
        const bool running = audio_ == MacCdAudio::Playing || audio_ == MacCdAudio::Paused;
        if (running && head_ >= stop_)
            audio_ = MacCdAudio::Idle;
        return;
    }
    if (op == MacCdPlayOp::SonyPlay && cdb.flagged()) {

        stop_ = at.first;
        if (head_ < stop_)
            audio_ = MacCdAudio::Playing;
        return;
    }
    seek_(at.first);
    if (op == MacCdPlayOp::SonyPlay) {
        if (by_track)
            stop_ = lead_out_();
        keep_stop_ahead_();
        audio_ = MacCdAudio::Playing;
        return;
    }
    if (by_track)
        stop_ = at.after;
    else
        keep_stop_ahead_();
    audio_ = cdb.flagged() ? MacCdAudio::Playing : MacCdAudio::Paused;
}

void MacCdTransport::command(const MacCdCdb& cdb) noexcept {
    TASTY_SEAT_BODY(MacCdTransport);
    const MacCdPlayOp op = cdb.op();
    if (op == MacCdPlayOp::ModeSelect) {
        ports_ = cdb.mode_ports().value_or(ports_);
        return;
    }
    if (op != MacCdPlayOp::SonyScan)
        scan_ = Scan::None;

    const auto pause = [this] {
        if (audio_ == MacCdAudio::Playing)
            audio_ = MacCdAudio::Paused;
    };
    const auto resume = [this] {
        if (audio_ == MacCdAudio::Paused)
            audio_ = MacCdAudio::Playing;
    };
    switch (op) {
        case MacCdPlayOp::ModeSelect:
            break;
        case MacCdPlayOp::SonyPause:
            cdb.pauses() ? pause() : resume();
            break;
        case MacCdPlayOp::PauseResume:
            cdb.resumes() ? resume() : pause();
            break;
        case MacCdPlayOp::SonyScan:
            scan_from_(cdb);
            break;
        case MacCdPlayOp::SonySearch:
        case MacCdPlayOp::SonyPlay:
        case MacCdPlayOp::SonyStop:
            sony_(cdb);
            break;
        case MacCdPlayOp::PlayAudioMsf:
            play_(Range{.first = cdb.play_msf().value_or(head_), .after = cdb.play_msf_end()});
            break;
        case MacCdPlayOp::PlayAudioTrack:
            if (const auto first = cdb.first_track())
                play_(tracks_(first->index(), cdb.after_last_track()));
            else
                audio_ = MacCdAudio::Idle;
            break;
        case MacCdPlayOp::PlayAudio10:
        case MacCdPlayOp::PlayAudio12: {
            const CdAddress first = cdb.play_block().value_or(head_);
            play_(Range{.first = first, .after = first.plus(cdb.play_length())});
            break;
        }
        case MacCdPlayOp::StopPlay:
        case MacCdPlayOp::Rezero:
        case MacCdPlayOp::Seek6:
        case MacCdPlayOp::Seek10:
            audio_ = MacCdAudio::Idle;
            break;
    }
}

std::optional<proto::Lba> MacCdTransport::next_frame() noexcept {
    TASTY_SEAT_BODY(MacCdTransport);
    if (audio_ != MacCdAudio::Playing || !toc_ || fetch_ >= stop_)
        return std::nullopt;
    const proto::Lba frame = fetch_.lba();
    fetch_ = fetch_.plus(kPlayStep);
    const proto::BlockCount step = scan_ == Scan::None ? kPlayStep : kScanStep;
    if (scan_ == Scan::Reverse) {
        head_ = head_.back(step);
    } else if (head_.steps_to(stop_, step)) {
        head_ = stop_;
        audio_ = MacCdAudio::Ended;
        scan_ = Scan::None;
    } else {
        head_ = head_.plus(step);
    }
    return frame;
}

MacCdPosition MacCdTransport::position() const noexcept {
    MacCdPosition out{.audio = audio_, .absolute = head_.msf()};
    CdAddress base{};
    if (toc_) {

        toc_->count.for_each_index([&](svc::TrackIndex i) {
            const MacCdToc::Row& row = toc_->rows[i];
            if (row.start > head_)
                return;
            base = row.start;
            out.track = i.number();
            out.control = row.control;
        });
    }
    out.relative = head_.since(base).msf();
    return out;
}

}
