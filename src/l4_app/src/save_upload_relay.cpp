// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/save_upload_relay.h"

#include <algorithm>
#include <cstring>
#include <span>
#include <utility>

#include "infra/message_sum.h"
#include "infra/span_cut.h"

namespace mister::app {

namespace {

[[nodiscard]] proto::SaveAct done(bool ok) noexcept {
    return infra::make<proto::SaveAct>(proto::SaveAct::Done{.ok = ok});
}

}

bool SaveUploadRelay::order(
    const cores::mra::NvramSave& image,
    std::string_view rel,
    const cores::SaveShape& shape
) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(SaveUploadRelay, A);

    const bool framed = shape.frames(image.size) && proto::FileSize::of(shape.lead) <= kMaxLead;
    if (image.size.empty() || rel.empty() || !framed || !rt_.order.rel.assign(rel)) {
        rt_.refused.add();
        return false;
    }
    rt_.order.image = image;
    rt_.order.frame = shape.frame;
    if (!shape.lead.empty())
        std::memcpy(rt_.order.lead.data(), shape.lead.data(), shape.lead.size());
    rt_.order.owed = true;
    return true;
}

void SaveUploadRelay::service_rt(proto::FioWordCount budget_words, bool fio_free) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(SaveUploadRelay, A);

    const proto::FioWordCount left = infra::affine::saturating_sub(
        budget_words,
        rt_.round_words.spent()
    );
    const bool may_act = left >= kMaxRoundWords && (rt_.open.has_value() || fio_free);
    if (rt_.pull_out && may_act) {
        if (Loan l = chan_.reap()) {
            rt_.unanswered = 0;
            land_(std::move(l));
        } else if (rt_.open && ++rt_.unanswered >= kActLivenessRounds) {

            rt_.liveness_drops.add();
            rt_.order.owed = false;
            cut_();
        }
    }
    if (rt_.pull_out)
        return;

    while (Loan l = chan_.reap())
        rt_.stale.add();
    if (rt_.order.owed)
        start_();
}

void SaveUploadRelay::forget() noexcept {
    TASTY_SEAT_BODY_MEDIATOR(SaveUploadRelay, A);
    rt_.stamp = rt_.stamp.next_core();
    cut_();
    rt_.order.owed = false;

    while (Loan l = chan_.reap())
        rt_.stale.add();
}

bool SaveUploadRelay::settled() const noexcept {
    return !rt_.pull_out && !rt_.order.owed;
}

bool SaveUploadRelay::drained() const noexcept {
    TASTY_SEAT_BODY_MEDIATOR(SaveUploadRelay, A);
    const Chan::Census c = chan_.census();
    return settled() && c.outbound == 0 && c.held_by_worker == 0;
}

proto::FioWordCount SaveUploadRelay::take_round_words() noexcept {
    return rt_.round_words.take();
}

void SaveUploadRelay::yield_to_reset() noexcept {
    TASTY_SEAT_BODY_MEDIATOR(SaveUploadRelay, A);
    rt_.order.owed = false;
    if (!rt_.pull_out)
        return;
    cut_();
}

void SaveUploadRelay::cut_() noexcept {
    rt_.unanswered = 0;
    if (rt_.open) {
        rt_.open.reset();
        rt_.round_words.charge(kCutWords);
    }
    if (!rt_.pull_out)
        return;
    rt_.pull_out = false;
    rt_.stamp = rt_.stamp.next_epoch();
}

void SaveUploadRelay::end_pull_() noexcept {
    rt_.unanswered = 0;
    if (rt_.open) {
        rt_.open.reset();
        rt_.round_words.charge(kCutWords);
    }
    rt_.pull_out = false;
}

void SaveUploadRelay::start_() noexcept {
    Loan l = chan_.acquire();
    if (!l)
        return;
    rt_.stamp = rt_.stamp.next_epoch();
    rt_.width = link_.width();
    const Ask::Start s = Ask::Start::of(rt_.order.image, rt_.width);
    l->ask = infra::make<Ask>(s, head_());
    l->act = {};
    (void)l->rel.assign(rt_.order.rel.view());
    l->frame = rt_.order.frame;
    const std::span<const std::uint8_t> lead = infra::affine::first(
        std::span<const std::uint8_t>(rt_.order.lead),
        rt_.order.frame.banks.lead
    );
    if (!lead.empty())
        std::memcpy(l->bytes.data(), lead.data(), lead.size());
    rt_.order.owed = false;
    rt_.pull_out = true;
    rt_.started.add();
    chan_.send(std::move(l));
}

void SaveUploadRelay::land_(Loan&& l) noexcept {
    const RelayStamp h = l->ask.head;
    if (!h.matches(rt_.stamp)) {
        rt_.stale.add();
        return;
    }
    if (!l.completed()) {
        rt_.stale.add();
        cut_();
        return;
    }
    infra::dispatch<infra::AllRouted>(l->act, *this, l);
}

void SaveUploadRelay::on(const proto::SaveAct::Done& d, Loan&) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(SaveUploadRelay, A);
    end_pull_();
    if (d.ok) {
        rt_.saved.add();
    } else {
        rt_.failed.add();
    }
}

void SaveUploadRelay::on(const proto::SaveAct::Open& o, Loan& l) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(SaveUploadRelay, A);
    if (rt_.open) {
        refuse_();
        return;
    }
    auto s = proto::link::UploadSession::begin(link_, o.index);
    rt_.round_words.charge(proto::save_act_words(o));
    if (!s) {
        fault_();
        return;
    }
    rt_.open.emplace(std::move(*s));
    resume_(l);
}

void SaveUploadRelay::on(const proto::SaveAct::Read& r, Loan& l) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(SaveUploadRelay, A);
    const proto::FioWordCount words = proto::save_act_words(r, rt_.width);

    if (!rt_.open || r.len == 0 || r.len > l->bytes.size() || words > kMaxRoundWords) {
        refuse_();
        return;
    }
    const auto got = rt_.open->read(std::span<std::uint8_t>(l->bytes.data(), r.len));
    rt_.round_words.charge(words);
    if (!got) {
        fault_();
        return;
    }
    resume_(l);
}

void SaveUploadRelay::on(const proto::SaveAct::Close& c, Loan& l) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(SaveUploadRelay, A);
    if (!rt_.open) {
        refuse_();
        return;
    }
    const auto ended = rt_.open->end();
    rt_.open.reset();
    rt_.round_words.charge(proto::save_act_words(c));
    if (!ended) {
        fault_();
        return;
    }
    resume_(l);
}

void SaveUploadRelay::misrouted(const proto::SaveAct&, Loan&) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(SaveUploadRelay, A);
    refuse_();
}

void SaveUploadRelay::resume_(Loan& l) noexcept {
    rt_.acts.add();
    l->ask = infra::make<Ask>(Ask::Resume{}, infra::head_of(l->ask));
    chan_.send(std::move(l));
}

void SaveUploadRelay::refuse_() noexcept {
    rt_.refused.add();
    cut_();
}

void SaveUploadRelay::fault_() noexcept {
    rt_.wire_faults.add();
    cut_();
}

void SaveUploadRelay::serve() noexcept {
    TASTY_SEAT_BODY_MEDIATOR(SaveUploadRelay, B);
    if (Job job = chan_.take()) {
        infra::dispatch<infra::AllRouted>(job->ask, *this, job);
        job.complete();
    }
}

void SaveUploadRelay::on(const Ask::Start& a, const RelayStamp& h, Job& job) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(SaveUploadRelay, B);
    io_.serving = h;
    const cores::mra::NvramSave image{.index = a.index, .size = proto::FileSize{a.size}};
    const std::span<const std::uint8_t> piece{job->bytes};
    const cores::SaveShape shape{
        .frame = job->frame,
        .lead = infra::affine::first_clamped(piece, job->frame.banks.lead)
    };
    job->act = io_.servant->start(image, job->rel.view(), a.width, shape);
}

void SaveUploadRelay::on(const Ask::Resume&, const RelayStamp& h, Job& job) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(SaveUploadRelay, B);
    if (!h.matches(io_.serving)) {
        job->act = done(false);
        return;
    }
    job->act = io_.servant->resume(
        std::span<const std::uint8_t, proto::kSavePieceBytes>(job->bytes)
    );
}

void SaveUploadRelay::misrouted(const Ask&, Job& job) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(SaveUploadRelay, B);
    job->act = done(false);
}

}
