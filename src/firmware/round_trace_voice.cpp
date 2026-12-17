// SPDX-License-Identifier: GPL-3.0-or-later
#include "round_trace_voice.h"

#include <optional>

#include "infra/error.h"
#include "infra/json_out.h"
#include "infra/message_sum.h"
#include "infra/wired_end.h"
#include "round_trace_record.h"

namespace mister::fw {

using infra::wired_end;

RoundTraceVoice::RoundTraceVoice(xthread::DiagLog& diag, reactor::RoundTraceLane& lane) noexcept
    : diag_(diag),
      lane_(lane),
      rx_(wired_end(lane.consumer(), "T-DIAG: round trace lane consumer minted twice")) {}

void RoundTraceVoice::drain(DiagSeq seq) noexcept {
    seq_ = seq;
    const reactor::MonoInstant now = std::chrono::steady_clock::now();
    if (now - window_ >= kTraceWindow) {
        voice_drops();
        window_ = now;
        spent_ = {};
    }
    for (std::size_t n = 0; n < reactor::RoundTraceLane::kCapacity; ++n) {
        const std::optional<reactor::RoundTrace> r = rx_.pop();
        if (!r)
            break;
        infra::dispatch<infra::AllRouted>(*r, *this);
    }
}

void RoundTraceVoice::on(const reactor::RoundTrace::SlowSteady& a) noexcept {
    render_(a.kKind, a.round);
}

void RoundTraceVoice::on(const reactor::RoundTrace::SlowLifecycle& a) noexcept {
    render_(a.kKind, a.round);
}

void RoundTraceVoice::render_(
    reactor::RoundTrace::Kind k,
    const reactor::RoundTrace::Round& r
) noexcept {
    TraceKindDrops& drops = drops_[infra::ordinal(k)];
    if (bytes_ >= kTraceBytesPerProcess) {
        drops.cap = drops.cap.added();
        return;
    }
    if (spent_ >= kTraceLinesPerWindow) {
        drops.budget = drops.budget.added();
        return;
    }
    infra::JsonOut o;
    seq_.open_record(o, RoundTraceRecord::kKey);
    to_json(o, r);
    o.end_record();

    const TraceBytes after = bytes_.plus(o.view().size() + 1);
    if (after > kTraceBytesPerProcess) {
        bytes_ = kTraceBytesPerProcess;
        drops.cap = drops.cap.added();
        return;
    }
    bytes_ = after;
    spent_ = spent_.next();
    diag_.append(o);
}

void RoundTraceVoice::voice_drops() noexcept {
    const reactor::RoundTraceLane::Losses lost = lane_.losses();
    for (const reactor::RoundTrace::Kind k : kTraceKinds) {
        TraceKindDrops& drops = drops_[infra::ordinal(k)];
        drops.lane.drops = lost.of(k);
        voice_("rtflight", k, drops.lane);
        voice_("rtflight_budget", k, drops.budget);
        voice_("rtflight_cap", k, drops.cap);
        drops = {drops.lane.voiced(), drops.budget.voiced(), drops.cap.voiced()};
    }
    if (misroutes_.moved()) {
        misroutes_ = misroutes_.voiced();
        diag_.appendf(
            "{\"t\":\"drops\",\"src\":\"rtflight_misrouted\",\"n\":%u}",
            misroutes_.drops
        );
    }
}

void RoundTraceVoice::voice_(const char* src, reactor::RoundTrace::Kind k, TraceDrops d) noexcept {
    if (d.moved())
        diag_.appendf(
            "{\"t\":\"drops\",\"src\":\"%s\",\"kind\":%u,\"n\":%u}",
            src,
            static_cast<unsigned>(infra::ordinal(k)),
            d.drops
        );
}

void RoundTraceVoice::misrouted(const reactor::RoundTrace&) noexcept {
    TASTY_SEAT_BODY(RoundTraceVoice);
    misroutes_ = misroutes_.added();
}

}
