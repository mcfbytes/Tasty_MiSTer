// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/prelude_composer.h"

#include <algorithm>
#include <cstring>
#include <utility>

#include "infra/prelude.h"
#include "svc/video/scaling_words.h"

namespace mister::app {

namespace {

constexpr proto::WindowFails kFailsNone{};

}

void PreludeComposer::arm(bool front_end, VideoStager& wire) noexcept {
    step_ = PreludeStep::Owed;
    bound_ok_ = false;
    began_ = false;
    fbuf_owed_ = false;
    filter_owed_ = false;
    front_end_ = front_end;
    set_.reset();
    held_ = {};
    flight_ = {};
    release_ = Release::None;
    mode_gen_ = proto::StageGen{};
    mode_edge_ = ModeEdge::None;
    caps_.reset();
    mode_in_block_done_ = shadow_done_ = tail_done_ = false;
    deadline_.reset();
    bare_ = false;
    bare_no_digests_ = false;
    wheel_active_ = false;
    pair_owed_ = false;
    restream_await_ = false;
    restream_deadline_.reset();
    restream_owed_ = false;
    gamma_cap_ = proto::ReplyWord{};
    shadow_cap_ = proto::ReplyWord{};
    answers_ = Answers{};
    stats_.arms.add();
    if (const auto b = wire.bound_core()) {
        bound_ = b->gen;
        bound_ok_ = true;
        wire.publish_prelude_level(PreludeLevel{.core = bound_, .settled = false});
    }
    publish_stats_();
}

void PreludeComposer::begin(const Inputs& in, AudioPump& audio) noexcept {
    if (step_ != PreludeStep::Owed)
        return;

    audio.load_for_core(in.core, front_end_, in.afilter_default);
    inputs_.ar_custom = in.ar_custom;
    inputs_.shadow = in.shadow;
    fbuf_owed_ = true;
}

void PreludeComposer::take_filters(std::unique_ptr<svc::video::FilterSet> set) noexcept {
    if (step_ == PreludeStep::Idle || step_ == PreludeStep::Done)
        return;
    set_ = std::move(set);
    filter_owed_ = set_ != nullptr;
}

Ex<void> PreludeComposer::publish(
    proto::UioOp op,
    std::span<const hal::LinkWord> w,
    VideoStager& wire
) {
    TASTY_SEAT_BODY(PreludeComposer);
    const Publish words{w};
    if (!words.fits_block()) {
        return std::unexpected(Error{Errc::slot_range, ERR_SITE(), words.detail()});
    }

    if (step_ == PreludeStep::Idle) {
        StagedFrame::Mode m{};
        m.m.opcode = op;
        m.m.count = words.count();
        const std::span<const hal::LinkWord> from = words.words();
        std::memcpy(m.m.w.data(), from.data(), from.size() * sizeof(hal::LinkWord));
        const bool burst = op == proto::UioOp::SetVideo;
        auto r = stage_(
            infra::make<StagedFrame>(m),
            StagedFrame::Kind::Mode,
            burst ? RepliesOwed{1} : RepliesOwed{},
            wire
        );
        if (r && burst)
            note_mode_staged_(wire);
        return r;
    }

    hold_(op, words);
    publish_stats_();
    return {};
}

void PreludeComposer::on_reply(
    const proto::LinkEvent::FrameReply& r,
    VideoStager& wire,
    AudioPump& audio
) noexcept {
    InFlight* f = find_flight_(r.gen);
    if (f == nullptr)
        return;
    if (r.fails != kFailsNone)
        stats_.errors.add();
    const StagedFrame::Kind kind = f->kind;
    if (f->remaining.is_set())
        f->remaining.settle_one();

    switch (kind) {
        case StagedFrame::Kind::FbufProbe:
            if (r.window == proto::LinkEvent::ReplyWindow::FbufAck)
                stats_.fb_ack = r.word;
            break;
        case StagedFrame::Kind::FbufProbes:
            switch (r.window) {
                case proto::LinkEvent::ReplyWindow::FbufAck:
                    stats_.fb_ack = r.word;
                    break;
                case proto::LinkEvent::ReplyWindow::HdmiInt:
                    stats_.hdmi_int = r.word;
                    answers_.hdmi_int = r.word;
                    break;
                case proto::LinkEvent::ReplyWindow::GammaCap:
                    stats_.gamma_cap = r.word;
                    gamma_cap_ = r.word;
                    break;
                case proto::LinkEvent::ReplyWindow::FltNum:
                case proto::LinkEvent::ReplyWindow::ShadowCap:
                case proto::LinkEvent::ReplyWindow::AfilterProbe:
                case proto::LinkEvent::ReplyWindow::ModeEmitted:
                case proto::LinkEvent::ReplyWindow::kCount:
                    break;
            }
            break;
        case StagedFrame::Kind::FilterMode:
            if (r.window != proto::LinkEvent::ReplyWindow::FltNum)
                break;
            if (restream_await_ && r.gen == restream_gen_) {
                on_restream_reply_(r);
            } else {
                on_fltnum_(r, wire, audio);
            }
            break;
        case StagedFrame::Kind::ShadowMask:
            stats_.sm_cap = r.word;
            shadow_cap_ = r.word;
            break;
        case StagedFrame::Kind::AudioTail:
            if (r.window == proto::LinkEvent::ReplyWindow::AfilterProbe) {
                stats_.af_flags = r.word;
                stats_.tail_fail = r.fails;
                if (!r.word.nonzero())
                    stats_.afilter_skips.add();
                audio.on_probe_reply(r.word, front_end_);
                finish_block_(wire, audio);
            }
            break;
        case StagedFrame::Kind::Mode:
        case StagedFrame::Kind::ModeInBlock:

            if (r.window == proto::LinkEvent::ReplyWindow::ModeEmitted && r.fails == kFailsNone) {

                caps_ = svc::ScalerCaps::of(r.word);
                if (r.gen == mode_gen_)
                    mode_edge_ = ModeEdge::Emitted;
            }
            break;
        case StagedFrame::Kind::CoeffChunk:
        case StagedFrame::Kind::ScalingPair:
        case StagedFrame::Kind::AudVol:
        case StagedFrame::Kind::AfilterPush:
        case StagedFrame::Kind::TableChunk:
        case StagedFrame::Kind::kCount:
            break;
    }
    publish_stats_();
}

void PreludeComposer::on_fltnum_(
    const proto::LinkEvent::FrameReply& r,
    VideoStager& wire,
    const AudioPump& audio
) noexcept {
    if (set_ == nullptr)
        return;
    if (r.fails == kFailsNone && r.word.nonzero()) {
        stats_.flt_flags = r.word;
        const svc::FltFlags flt = FilterReply::of(r.word).flags();

        svc::video::VideoSample s{};
        s.flt_flags = flt;
        vert_ = svc::video::video_timing::select_vfilter(s, set_->enabled());
        fmt_ = flt.format();
        const svc::video::FilterBank& h = set_->bank(svc::video::VFilter::Horz);
        const svc::video::FilterBank& b = set_->bank(vert_);
        plan_ = svc::video::plan_filter_banks(
            h,
            b,
            fmt_,
            !svc::video::same_digest(h, sent_h_),
            !svc::video::same_digest(b, sent_v_)
        );
        if (plan_.count == 0) {

            bare_ = true;
            step_ = PreludeStep::Streaming;
            stats_.steps.add();
        } else {
            seg_ = {};
            cursor_ = {};
            step_ = PreludeStep::Streaming;
            stats_.steps.add();
        }
        return;
    }

    stats_.coeff_skips.add();
    sent_h_ = svc::video::FilterBank{};
    sent_v_ = svc::video::FilterBank{};
    begin_release_(wire, audio);
}

void PreludeComposer::on_restream_reply_(const proto::LinkEvent::FrameReply& r) noexcept {
    restream_await_ = false;
    restream_deadline_.reset();
    if (r.fails != kFailsNone || !r.word.nonzero()) {

        stats_.coeff_skips.add();
        return;
    }
    stats_.flt_flags = r.word;
    restream_flags_ = FilterReply::of(r.word).flags();
    restream_owed_ = true;
}

void PreludeComposer::expire_restream_() noexcept {
    if (InFlight* f = find_flight_(restream_gen_))
        f->remaining = RepliesOwed{};
    restream_await_ = false;
    restream_deadline_.reset();
    stats_.barrier_timeouts.add();
}

bool PreludeComposer::restream(
    std::unique_ptr<svc::video::FilterSet> set,
    VideoStager& wire
) noexcept {
    TASTY_SEAT_BODY(PreludeComposer);
    if (set == nullptr || !idle() || !wire.may_stage())
        return false;
    const StagedFrame::FilterMode m{.mode = set->filter_mode()};
    if (!stage_(infra::make<StagedFrame>(m), StagedFrame::Kind::FilterMode, RepliesOwed{1}, wire))
        return false;
    set_ = std::move(set);
    restream_gen_ = wire.staged_generation();
    restream_await_ = true;
    restream_deadline_ = os::Deadline::at_point(now() + kReplyDeadline);
    stats_.steps.add();
    return true;
}

bool PreludeComposer::idle() const noexcept {
    return step_ == PreludeStep::Idle
        && bound_ok_
        && release_ == Release::None
        && !wheel_active_
        && !restream_await_
        && !restream_owed_;
}

void PreludeComposer::open_composition_(const svc::video::VideoSample& s) noexcept {
    wheel_active_ = true;
    bare_ = false;
    seg_ = {};
    cursor_ = {};
    if (set_ == nullptr) {

        fmt_ = svc::FltFlags{}.format();
        vert_ = svc::video::VFilter::Horz;
        bare_ = true;
        return;
    }
    fmt_ = s.flt_flags.format();
    vert_ = svc::video::video_timing::select_vfilter(s, set_->enabled());
    const svc::video::FilterBank& h = set_->bank(svc::video::VFilter::Horz);
    const svc::video::FilterBank& b = set_->bank(vert_);
    plan_ = svc::video::plan_filter_banks(
        h,
        b,
        fmt_,
        !svc::video::same_digest(h, sent_h_),
        !svc::video::same_digest(b, sent_v_)
    );
    bare_ = !plan_.covers(seg_);
}

void PreludeComposer::service_stream_(VideoStager& wire, const AudioPump& audio) noexcept {
    if (step_ != PreludeStep::Streaming || set_ == nullptr)
        return;

    if (release_ != Release::None)
        return;
    if (bare_) {
        if (!wire.may_stage())
            return;
        StagedFrame::CoeffChunk c{};
        if (!stage_(
                infra::make<StagedFrame>(c),
                StagedFrame::Kind::CoeffChunk,
                RepliesOwed{},
                wire
            ))
            return;
        stats_.chunks.add();
        bare_ = false;
        if (!bare_no_digests_) {
            sent_h_ = set_->bank(svc::video::VFilter::Horz);
            sent_v_ = set_->bank(vert_);
        }
        bare_no_digests_ = false;
        begin_release_(wire, audio);
        return;
    }
    const std::size_t total = svc::video::filter_bank_word_count(fmt_);
    while (wire.may_stage()) {
        const svc::FilterSendPlan::Seg& seg = plan_.seg(seg_);
        const svc::video::FilterBank& b = svc::is_vert(seg.bank)
            ? set_->bank(vert_)
            : set_->bank(svc::video::VFilter::Horz);
        const auto& ph = svc::is_adaptive(seg.bank) ? b.adaptive : b.phases;

        const std::size_t at = cursor_.wire_offset(svc::FilterAddressGrid{});
        const ChunkWords words{std::min(total - at, kCoeffChunkWords)};
        StagedFrame::CoeffChunk c{};
        c.count = words.frame_words();
        words.fill(c.w, cursor_, [&](svc::FilterBankWordIndex word) {
            return svc::video::filter_bank_word(
                std::span<const svc::video::FilterPhase>(ph),
                fmt_,
                seg.bank,
                word
            );
        });
        if (!stage_(
                infra::make<StagedFrame>(c),
                StagedFrame::Kind::CoeffChunk,
                RepliesOwed{},
                wire
            ))
            return;
        stats_.chunks.add();
        stats_.coeff_words.add(words.stats_word());
        stats_.steps.add();
        cursor_ = words.past(cursor_);
        if (cursor_.wire_offset(svc::FilterAddressGrid{}) < total)
            continue;
        cursor_ = svc::FilterBankWordIndex{};
        seg_ = seg_.next();
        if (plan_.covers(seg_))
            continue;

        sent_h_ = set_->bank(svc::video::VFilter::Horz);
        sent_v_ = set_->bank(vert_);
        begin_release_(wire, audio);
        return;
    }
}

void PreludeComposer::service_wheel_(VideoStager& wire) noexcept {

    if (step_ != PreludeStep::Idle || !bound_ok_ || !w_.sends_filters)
        return;
    if (restream_await_ && restream_deadline_ && restream_deadline_->expired_at(now()))
        expire_restream_();
    const auto core = wire.bound_core();
    const auto latch = wire.geo_latch();

    const bool latch_ok = core && latch && latch->core_seq == core->core_seq;

    if (!wheel_active_ && restream_owed_) {

        restream_owed_ = false;
        svc::video::VideoSample s = latch_ok ? latch->sample : svc::video::VideoSample{};
        s.flt_flags = restream_flags_;
        open_composition_(s);
    }
    if (latch_ok && !wheel_active_ && latch->filter_seq != last_filter_seq_) {

        last_filter_seq_ = latch->filter_seq;
        open_composition_(latch->sample);
    }

    while (wheel_active_ && wire.may_stage()) {
        if (bare_) {
            StagedFrame::CoeffChunk c{};
            if (!stage_(
                    infra::make<StagedFrame>(c),
                    StagedFrame::Kind::CoeffChunk,
                    RepliesOwed{},
                    wire
                ))
                break;
            stats_.chunks.add();
            bare_ = false;
            wheel_active_ = false;
            break;
        }
        const std::size_t total = svc::video::filter_bank_word_count(fmt_);
        const svc::FilterSendPlan::Seg& seg = plan_.seg(seg_);
        const svc::video::FilterBank& b = svc::is_vert(seg.bank)
            ? set_->bank(vert_)
            : set_->bank(svc::video::VFilter::Horz);
        const auto& ph = svc::is_adaptive(seg.bank) ? b.adaptive : b.phases;
        const std::size_t at = cursor_.wire_offset(svc::FilterAddressGrid{});
        const ChunkWords words{std::min(total - at, kCoeffChunkWords)};
        StagedFrame::CoeffChunk c{};
        c.count = words.frame_words();
        words.fill(c.w, cursor_, [&](svc::FilterBankWordIndex word) {
            return svc::video::filter_bank_word(
                std::span<const svc::video::FilterPhase>(ph),
                fmt_,
                seg.bank,
                word
            );
        });
        if (!stage_(
                infra::make<StagedFrame>(c),
                StagedFrame::Kind::CoeffChunk,
                RepliesOwed{},
                wire
            ))
            break;
        stats_.chunks.add();
        stats_.coeff_words.add(words.stats_word());
        cursor_ = words.past(cursor_);
        if (cursor_.wire_offset(svc::FilterAddressGrid{}) < total)
            continue;
        cursor_ = svc::FilterBankWordIndex{};
        seg_ = seg_.next();
        if (plan_.covers(seg_))
            continue;

        sent_h_ = set_->bank(svc::video::VFilter::Horz);
        sent_v_ = set_->bank(vert_);
        wheel_active_ = false;
    }

    if (wheel_active_ || !latch_ok || w_.output == hal::OutputKind::Fixed)
        return;
    if (const auto now_latch = wire.geo_latch();
        now_latch && now_latch->scaling_seq != last_scaling_seq_) {
        pair_owed_ = true;
    }
    if (pair_owed_) {
        if (!wire.may_stage())
            return;
        const auto at = wire.geo_latch();
        if (!at)
            return;
        const svc::video::ScalingWords words = svc::video::scaling_words(
            at->sample,
            wire.published_policy()
        );
        const StagedFrame::ScalingPair p{.words = words};
        if (!stage_(
                infra::make<StagedFrame>(p),
                StagedFrame::Kind::ScalingPair,
                RepliesOwed{},
                wire
            ))
            return;
        pair_owed_ = false;
        last_scaling_seq_ = at->scaling_seq;
    }
}

void PreludeComposer::service(VideoStager& wire, AudioPump& audio) noexcept {

    if (step_ == PreludeStep::Owed && !bound_ok_) {
        if (const auto b = wire.bound_core()) {
            bound_ = b->gen;
            bound_ok_ = true;
            wire.publish_prelude_level(PreludeLevel{.core = bound_, .settled = false});
        }
    }

    if (w_.output == hal::OutputKind::Fixed
        && step_ == PreludeStep::Owed
        && bound_ok_
        && !began_
        && fbuf_owed_
        && wire.may_stage()
        && stage_(
            infra::make<StagedFrame>(StagedFrame::FbufProbe{}),
            StagedFrame::Kind::FbufProbe,
            kFbufProbeReplies,
            wire
        )) {
        fbuf_owed_ = false;
        began_ = true;
        if (!w_.sends_filters || !filter_owed_ || set_ == nullptr) {
            filter_owed_ = false;
            mode_in_block_done_ = shadow_done_ = true;
            tail_done_ = false;
            release_ = Release::AudioTail;
        }
        stats_.steps.add();
    }

    if (w_.output != hal::OutputKind::Fixed
        && step_ == PreludeStep::Owed
        && bound_ok_
        && !began_
        && fbuf_owed_
        && wire.may_stage()) {
        const StagedFrame::FbufProbes p{.ar_custom = inputs_.ar_custom};
        if (stage_(
                infra::make<StagedFrame>(p),
                StagedFrame::Kind::FbufProbes,
                kFbufProbesReplies,
                wire
            )) {
            fbuf_owed_ = false;
            began_ = true;
            stats_.steps.add();
        }
    }
    if (step_ == PreludeStep::Owed
        && bound_ok_
        && began_
        && filter_owed_
        && set_ != nullptr
        && wire.may_stage()) {
        const StagedFrame::FilterMode m{.mode = set_->filter_mode()};
        if (stage_(
                infra::make<StagedFrame>(m),
                StagedFrame::Kind::FilterMode,
                RepliesOwed{1},
                wire
            )) {
            filter_owed_ = false;
            step_ = PreludeStep::AwaitFltNum;
            deadline_ = os::Deadline::at_point(now() + kReplyDeadline);
            stats_.steps.add();
        }
    }

    if (step_ == PreludeStep::AwaitFltNum && deadline_ && deadline_->expired_at(now())) {

        stats_.barrier_timeouts.add();
        deadline_.reset();
        if (set_ != nullptr) {
            fmt_ = svc::FltFlags{}.format();
            vert_ = svc::video::VFilter::Horz;
            bare_ = true;
            bare_no_digests_ = true;
            step_ = PreludeStep::Streaming;
            stats_.steps.add();
        } else {
            begin_release_(wire, audio);
        }
    }

    service_stream_(wire, audio);

    if (release_ != Release::None)
        release_step_(wire, audio);

    service_wheel_(wire);

    if (step_ == PreludeStep::AwaitTail && deadline_ && deadline_->expired_at(now())) {

        stats_.barrier_timeouts.add();
        deadline_.reset();
        if (release_ == Release::AudioTail)
            return;
        if (step_ != PreludeStep::Done)
            finish_block_(wire, audio);
    }

    publish_stats_();
}

void PreludeComposer::begin_release_(VideoStager& wire, const AudioPump& audio) noexcept {
    release_ = Release::ModeInBlock;
    mode_in_block_done_ = shadow_done_ = tail_done_ = false;

    if (w_.output == hal::OutputKind::Fixed)
        mode_in_block_done_ = true;
    release_step_(wire, audio);
}

void PreludeComposer::release_step_(VideoStager& wire, const AudioPump& audio) noexcept {
    if (release_ == Release::ModeInBlock) {
        if (!mode_in_block_done_) {
            if (const Held* held = std::as_const(*this).find_held_(proto::UioOp::SetVideo)) {
                if (!wire.may_stage())
                    return;
                StagedFrame::ModeInBlock m{};
                m.m.opcode = held->op;
                m.m.count = held->n;
                const std::span<const hal::LinkWord> words = held->words();
                std::memcpy(m.m.w.data(), words.data(), words.size() * sizeof(hal::LinkWord));
                if (!stage_(
                        infra::make<StagedFrame>(m),
                        StagedFrame::Kind::ModeInBlock,
                        RepliesOwed{1},
                        wire
                    ))
                    return;
                note_mode_staged_(wire);
                release_held_(proto::UioOp::SetVideo);
            }
            mode_in_block_done_ = true;
        }
        release_ = Release::ShadowMask;
    }
    if (release_ == Release::ShadowMask) {
        if (!shadow_done_) {
            if (!wire.may_stage())
                return;
            const StagedFrame::ShadowMask s{.flag = inputs_.shadow};
            if (!stage_(
                    infra::make<StagedFrame>(s),
                    StagedFrame::Kind::ShadowMask,
                    RepliesOwed{1},
                    wire
                ))
                return;
            shadow_done_ = true;
        }
        release_ = Release::AudioTail;
    }
    if (release_ == Release::AudioTail) {
        if (!tail_done_) {
            if (!wire.may_stage())
                return;
            const StagedFrame::AudioTail t = audio.tail(front_end_);
            if (!stage_(
                    infra::make<StagedFrame>(t),
                    StagedFrame::Kind::AudioTail,
                    RepliesOwed{1},
                    wire
                ))
                return;
            tail_done_ = true;
            step_ = PreludeStep::AwaitTail;
            deadline_ = os::Deadline::at_point(now() + kReplyDeadline);
            stats_.steps.add();
        }
        release_ = Release::None;
    }
    if (release_ == Release::Modes) {

        for (std::size_t i = 0; i < held_.size(); ++i) {
            if (!held_[i].live)
                continue;
            if (!wire.may_stage())
                return;
            StagedFrame::Mode m{};
            m.m.opcode = held_[i].op;
            m.m.count = held_[i].n;
            const std::span<const hal::LinkWord> words = std::as_const(held_)[i].words();
            std::memcpy(m.m.w.data(), words.data(), words.size() * sizeof(hal::LinkWord));
            const bool burst = m.m.opcode == proto::UioOp::SetVideo;
            if (!stage_(
                    infra::make<StagedFrame>(m),
                    StagedFrame::Kind::Mode,
                    burst ? RepliesOwed{1} : RepliesOwed{},
                    wire
                ))
                return;
            if (burst)
                note_mode_staged_(wire);
            held_[i].live = false;
            held_[i].n = FrameWordCount{};
        }
        wire.publish_prelude_level(PreludeLevel{.core = bound_, .settled = true});
        step_ = PreludeStep::Idle;
        release_ = Release::None;
        stats_.steps.add();
    }
}

void PreludeComposer::finish_block_(VideoStager& wire, const AudioPump& audio) noexcept {
    if (step_ == PreludeStep::Done)
        return;
    step_ = PreludeStep::Done;
    stats_.completions.add();

    answers_.completions = PreludeCompletions{stats_.completions};
    deadline_.reset();
    release_ = Release::Modes;
    release_step_(wire, audio);
}

void PreludeComposer::abandon() noexcept {
    step_ = PreludeStep::Idle;
    bound_ok_ = false;
    began_ = false;
    fbuf_owed_ = false;
    filter_owed_ = false;
    set_.reset();
    held_ = {};
    flight_ = {};
    release_ = Release::None;
    mode_gen_ = proto::StageGen{};
    mode_edge_ = ModeEdge::None;
    deadline_.reset();
    bare_ = false;
    bare_no_digests_ = false;
    wheel_active_ = false;
    pair_owed_ = false;
    restream_await_ = false;
    restream_deadline_.reset();
    restream_owed_ = false;
    gamma_cap_ = proto::ReplyWord{};
    shadow_cap_ = proto::ReplyWord{};

    bound_ = proto::BindGeneration{};
    publish_stats_();
}

bool PreludeComposer::holding_mode() const noexcept {
    return find_held_(proto::UioOp::SetVideo) != nullptr;
}

PreludeComposer::HeldCount PreludeComposer::held_count_() const noexcept {
    HeldCount n{};
    for (const Held& h : held_)
        if (h.live)
            n.add_one();
    return n;
}

PreludeComposer::Held* PreludeComposer::find_held_(proto::UioOp op) noexcept {
    for (Held& h : held_)
        if (h.live && h.op == op)
            return &h;
    return nullptr;
}

const PreludeComposer::Held* PreludeComposer::find_held_(proto::UioOp op) const noexcept {
    for (const Held& h : held_)
        if (h.live && h.op == op)
            return &h;
    return nullptr;
}

void PreludeComposer::release_held_(proto::UioOp op) noexcept {
    if (Held* h = find_held_(op)) {
        h->live = false;
        h->n = FrameWordCount{};
    }
}

void PreludeComposer::note_mode_staged_(const VideoStager& wire) noexcept {
    mode_gen_ = wire.staged_generation();
    mode_edge_ = ModeEdge::None;
}

void PreludeComposer::hold_(proto::UioOp op, Publish words) noexcept {
    const std::span<const hal::LinkWord> from = words.words();
    if (Held* h = find_held_(op)) {
        h->n = words.count();
        std::memcpy(h->w.data(), from.data(), from.size() * sizeof(hal::LinkWord));
        return;
    }
    for (Held& h : held_) {
        if (h.live)
            continue;
        h.live = true;
        h.op = op;
        h.n = words.count();
        std::memcpy(h.w.data(), from.data(), from.size() * sizeof(hal::LinkWord));
        stats_.parked.add();
        return;
    }

    stats_.errors.add();
}

PreludeComposer::InFlight* PreludeComposer::find_flight_(proto::StageGen gen) noexcept {
    for (InFlight& f : flight_)
        if (f.remaining.is_set() && f.gen == gen)
            return &f;
    return nullptr;
}

bool PreludeComposer::owns(proto::StageGen gen) const noexcept {
    for (const InFlight& f : flight_)
        if (f.remaining.is_set() && f.gen == gen)
            return true;
    return false;
}

Ex<void> PreludeComposer::stage_(
    const StagedFrame& f,
    StagedFrame::Kind kind,
    RepliesOwed replies,
    VideoStager& wire
) noexcept {
    if (!wire.may_stage())
        return std::unexpected(Error{Errc::would_block, ERR_SITE(), 0});
    auto r = wire.stage(f, bound_);
    if (!r)
        return r;
    if (replies.is_set()) {
        for (InFlight& slot : flight_) {
            if (slot.remaining.is_set())
                continue;
            slot.gen = wire.staged_generation();
            slot.kind = kind;
            slot.remaining = replies;
            break;
        }
    }
    return {};
}

void PreludeComposer::publish_stats_() noexcept {
    stats_.step = step_;
    stats_.parked.set(held_count_().stats_word());
    w_.stats_cell.publish(stats_);
}

}
