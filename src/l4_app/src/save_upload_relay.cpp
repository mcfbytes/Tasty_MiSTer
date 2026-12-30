// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/save_upload_relay.h"

#include <algorithm>
#include <cstring>
#include <optional>
#include <span>
#include <utility>

#include "infra/message_sum.h"
#include "infra/span_cut.h"
#include "proto/link/wire.h"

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
    if (!rt_.pull_out)
        rt_.unopened = {};
    return true;
}

void SaveUploadRelay::service_rt(
    proto::link::Wire& wire,
    proto::FioWordCount budget_words,
    bool fio_free
) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(SaveUploadRelay, A);

    const proto::FioWordCount left = infra::affine::saturating_sub(
        budget_words,
        rt_.round_words.spent()
    );
    const bool may_act = left >= kMaxRoundWords && (rt_.open.has_value() || fio_free);
    if (rt_.pull_out && may_act) {
        if (Loan l = chan_.reap()) {
            rt_.unanswered = {};
            rt_.unopened = {};
            land_(wire, std::move(l));
        } else if (rt_.open) {
            rt_.unanswered.add();
            if (rt_.unanswered.reached(kActLivenessRounds)) {

                rt_.liveness_drops.add();
                rt_.order.owed = false;
                count_loss_();
                cut_(wire);
            }
        }
    }

    if (may_act && !rt_.open && window_owed()) {
        rt_.unopened.add();
        if (rt_.unopened.reached(kOpenBoundRounds))
            rt_.liveness_drops.add();
    }
    if (rt_.pull_out)
        return;

    while (Loan l = chan_.reap())
        stale_(l);
    if (rt_.order.owed)
        start_(wire.port().width());
}

void SaveUploadRelay::forget(proto::link::Wire& wire) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(SaveUploadRelay, A);
    if (unwritten_())
        rt_.lost.add();
    leave_();
    rt_.stamp = rt_.stamp.next_core();
    cut_(wire);
    rt_.order.owed = false;

    while (Loan l = chan_.reap())
        stale_(l);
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

void SaveUploadRelay::yield_to_reset(proto::link::Wire& wire) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(SaveUploadRelay, A);
    if (unwritten_())
        rt_.lost.add();
    leave_();
    rt_.order.owed = false;
    if (!rt_.pull_out)
        return;
    cut_(wire);
}

void SaveUploadRelay::count_loss_() noexcept {
    if (!rt_.order.owed)
        rt_.lost.add();
}

void SaveUploadRelay::leave_() noexcept {
    if (rt_.pull_out && rt_.closed)
        rt_.left = rt_.stamp;
}

void SaveUploadRelay::stale_(const Loan& l) noexcept {
    if (!rt_.left || !l->ask.head.matches(*rt_.left)) {
        rt_.stale.add();
        return;
    }
    rt_.left.reset();
    const std::optional<proto::SaveAct::Done> verdict = l.completed()
        ? infra::as<proto::SaveAct::Done>(l->act)
        : std::nullopt;
    if (verdict && verdict->ok) {
        rt_.saved.add();
        return;
    }

    rt_.failed.add();
    rt_.lost.add();
}

void SaveUploadRelay::cut_(proto::link::Wire& wire) noexcept {
    rt_.unanswered = {};
    close_window_(wire);
    if (!rt_.pull_out)
        return;
    rt_.pull_out = false;
    rt_.stamp = rt_.stamp.next_epoch();
}

void SaveUploadRelay::end_pull_(proto::link::Wire& wire) noexcept {
    rt_.unanswered = {};
    close_window_(wire);
    rt_.pull_out = false;
}

void SaveUploadRelay::close_window_(proto::link::Wire& wire) noexcept {
    if (!rt_.open)
        return;
    (void)rt_.open->end(wire.port());
    rt_.open.reset();
    wire.line().release(proto::link::LinkLine::Window::Upload);
    rt_.round_words.charge(kCutWords);
}

void SaveUploadRelay::start_(hal::Width width) noexcept {
    Loan l = chan_.acquire();
    if (!l)
        return;
    rt_.stamp = rt_.stamp.next_epoch();
    rt_.width = width;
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
    rt_.closed = false;
    rt_.unopened = {};
    rt_.started.add();
    chan_.send(std::move(l));
}

void SaveUploadRelay::land_(proto::link::Wire& wire, Loan&& l) noexcept {
    const RelayStamp h = l->ask.head;
    if (!h.matches(rt_.stamp)) {
        stale_(l);
        return;
    }
    if (!l.completed()) {
        rt_.stale.add();
        count_loss_();
        cut_(wire);
        return;
    }
    infra::dispatch<infra::AllRouted>(l->act, *this, l, wire);
}

void SaveUploadRelay::on(const proto::SaveAct::Done& d, Loan&, proto::link::Wire& wire) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(SaveUploadRelay, A);
    end_pull_(wire);
    if (d.ok) {
        rt_.saved.add();
    } else {
        rt_.failed.add();
        count_loss_();
    }
}

void SaveUploadRelay::on(const proto::SaveAct::Open& o, Loan& l, proto::link::Wire& wire) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(SaveUploadRelay, A);

    if (rt_.open || !wire.line().claim(proto::link::LinkLine::Window::Upload)) {
        refuse_(wire);
        return;
    }
    auto s = proto::link::UploadSession::begin(wire.port(), o.index);
    rt_.round_words.charge(proto::save_act_words(o));
    if (!s) {
        wire.line().release(proto::link::LinkLine::Window::Upload);
        fault_(wire);
        return;
    }
    rt_.open.emplace(std::move(*s));
    resume_(l);
}

void SaveUploadRelay::on(const proto::SaveAct::Read& r, Loan& l, proto::link::Wire& wire) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(SaveUploadRelay, A);
    const proto::FioWordCount words = proto::save_act_words(r, rt_.width);

    if (!rt_.open || r.len == 0 || r.len > l->bytes.size() || words > kMaxRoundWords) {
        refuse_(wire);
        return;
    }
    const auto got = rt_.open->read(wire.port(), std::span<std::uint8_t>(l->bytes.data(), r.len));
    rt_.round_words.charge(words);
    if (!got) {
        fault_(wire);
        return;
    }
    resume_(l);
}

void SaveUploadRelay::on(
    const proto::SaveAct::Close& c,
    Loan& l,
    proto::link::Wire& wire
) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(SaveUploadRelay, A);
    if (!rt_.open) {
        refuse_(wire);
        return;
    }
    const auto ended = rt_.open->end(wire.port());
    rt_.open.reset();
    wire.line().release(proto::link::LinkLine::Window::Upload);
    rt_.round_words.charge(proto::save_act_words(c));
    if (!ended) {
        fault_(wire);
        return;
    }
    rt_.closed = true;
    resume_(l);
}

void SaveUploadRelay::misrouted(const proto::SaveAct&, Loan&, proto::link::Wire& wire) noexcept {
    TASTY_SEAT_BODY_MEDIATOR(SaveUploadRelay, A);
    refuse_(wire);
}

void SaveUploadRelay::resume_(Loan& l) noexcept {
    rt_.acts.add();
    l->ask = infra::make<Ask>(Ask::Resume{}, infra::head_of(l->ask));
    chan_.send(std::move(l));
}

void SaveUploadRelay::refuse_(proto::link::Wire& wire) noexcept {
    rt_.refused.add();
    count_loss_();
    cut_(wire);
}

void SaveUploadRelay::fault_(proto::link::Wire& wire) noexcept {
    rt_.wire_faults.add();
    count_loss_();
    cut_(wire);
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
