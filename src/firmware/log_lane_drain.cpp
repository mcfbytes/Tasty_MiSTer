// SPDX-License-Identifier: GPL-3.0-or-later
#include "log_lane_drain.h"

#include <concepts>
#include <limits>
#include <type_traits>
#include <utility>

#include "app/log_clock.h"
#include "app/log_rec_dispatch.h"
#include "infra/error.h"
#include "infra/message_sum.h"
#include "infra/narrow_duration.h"
#include "infra/wired_end.h"
#include "load_refusal_log.h"
#include "log_line.h"

namespace mister::fw {

using infra::wired_end;

namespace {

template <class B>
concept LogByte = std::same_as<B, std::uint8_t>
    || (std::is_enum_v<B> && std::same_as<std::underlying_type_t<B>, std::uint8_t>);

template <LogByte B>
[[nodiscard]] constexpr std::uint8_t log_byte(B b) noexcept {
    if constexpr (std::is_enum_v<B>) {
        return std::to_underlying(b);
    } else {
        return b;
    }
}

template <LogByte... Bytes>
[[nodiscard]] constexpr std::uint32_t pack_bytes(Bytes... bytes) noexcept {
    constexpr unsigned kByteBits = std::numeric_limits<std::uint8_t>::digits;
    std::uint32_t word = 0;
    ((word = (word << kByteBits) | log_byte(bytes)), ...);
    return word;
}

}

LogLaneDrain::LogLaneDrain(
    xthread::DiagLog& diag,
    app::LogLane& rt_lane,
    infra::OptRef<app::MainLogLane> main_lane
) noexcept
    : diag_(diag),
      lane_rt_(rt_lane),
      rt_rx_(wired_end(rt_lane.consumer(), "T-DIAG: RT log lane consumer minted twice")),
      lane_main_(main_lane),
      main_rx_(
          main_lane
              ? wired_end(main_lane->consumer(), "T-DIAG: MAIN log lane consumer minted twice")
              : app::MainLogLane::Consumer{}
      ) {}

void LogLaneDrain::line_(
    app::LogRec::Kind k,
    const app::LogRec::Head& h,
    std::uint32_t a,
    std::uint32_t b
) noexcept {
    line_(k, h, {.a = infra::DecimalText{a}, .b = infra::DecimalText{b}});
}

void LogLaneDrain::line_(
    app::LogRec::Kind k,
    const app::LogRec::Head& h,
    const LogWords& w
) noexcept {
    append_log_line(diag_, k, h, w);
}

void LogLaneDrain::line_(
    app::LogRec::Kind k,
    const app::LogRec::Head& h,
    infra::Nanos32 a,
    ServiceSlot slot
) noexcept {
    line_(k, h, a.count(), slot.wire());
}

void LogLaneDrain::line_(
    app::LogRec::Kind k,
    const app::LogRec::Head& h,
    proto::SlotIndex slot
) noexcept {
    line_(k, h, {.a = infra::DecimalText{0u}, .b = slot.text()});
}

void LogLaneDrain::render(const app::LogRec& r) noexcept {
    infra::dispatch<app::LogRecRoutes>(r, *this);
}

LogLaneDrain::MissWindow::Line LogLaneDrain::MissWindow::look(
    std::chrono::nanoseconds at
) noexcept {
    TASTY_SEAT_BODY(MissWindow);
    if (!opened || at < *opened || at - *opened >= kSpan) {
        opened = at;
        printed = {};
        told = false;
    }
    if (printed != kMostLines) {
        printed.add();
        return Line::Print;
    }
    held.add();
    return std::exchange(told, true) ? Line::Held : Line::FirstHeld;
}

void LogLaneDrain::on(const app::LogRec::DeadlineMiss& a, const app::LogRec::Head& h) noexcept {
    switch (misses_.look(h.t)) {
        case MissWindow::Line::Print:
            line_(a.kKind, h, a.over, a.slot);
            return;
        case MissWindow::Line::FirstHeld:
            diag_.appendf(
                "{\"t\":\"drops\",\"src\":\"log_held\",\"n\":%s}",
                misses_.held.text().c_str()
            );
            return;
        case MissWindow::Line::Held:
            return;
    }
}

void LogLaneDrain::on(
    const app::LogRec::SessionTransition& a,
    const app::LogRec::Head& h
) noexcept {
    line_(a.kKind, h, a.dwell.count(), pack_bytes(a.from, a.to));
}

void LogLaneDrain::on(const app::LogRec::StagingRung& a, const app::LogRec::Head& h) noexcept {
    line_(a.kKind, h, a.rung.count(), a.rung_pc);
}

void LogLaneDrain::on(const app::LogRec::CoreLoad& a, const app::LogRec::Head& h) noexcept {
    line_(a.kKind, h, a.load.count(), 0);
}

void LogLaneDrain::on(const app::LogRec::CoreUnload& a, const app::LogRec::Head& h) noexcept {
    line_(a.kKind, h, a.detach.count(), 0);
}

void LogLaneDrain::on(const app::LogRec::Mount& a, const app::LogRec::Head& h) noexcept {
    line_(a.kKind, h, a.slot);
}

void LogLaneDrain::on(const app::LogRec::Unmount& a, const app::LogRec::Head& h) noexcept {
    line_(a.kKind, h, a.slot);
}

void LogLaneDrain::on(const app::LogRec::Refusal& a, const app::LogRec::Head& h) noexcept {
    line_(a.kKind, h, errc_code(a.code), infra::line_of(a.site));
}

void LogLaneDrain::on(const app::LogRec::RingLoss& a, const app::LogRec::Head& h) noexcept {
    line_(a.kKind, h, a.losses, app::sat_u32(infra::ordinal(a.lost)));
}

void LogLaneDrain::on(const app::LogRec::DoorbellBound& a, const app::LogRec::Head& h) noexcept {
    line_(
        a.kKind,
        h,
        {.a = a.cause_base.text(), .b = infra::DecimalText{pack_bytes(a.klass, a.line)}}
    );
}

void LogLaneDrain::on(const app::LogRec::DoorbellPolling& a, const app::LogRec::Head& h) noexcept {
    line_(a.kKind, h, errc_code(a.why), pack_bytes(a.klass, a.line));
}

void LogLaneDrain::on(const app::LogRec::PhaseTolerated& a, const app::LogRec::Head& h) noexcept {
    line_(a.kKind, h, pack_bytes(a.stimulus), pack_bytes(a.phase, a.under));
}

void LogLaneDrain::on(const app::LogRec::ConfStrArrived& a, const app::LogRec::Head& h) noexcept {
    line_(
        a.kKind,
        h,
        {.a = a.bind_gen.text(),
         .b = infra::DecimalText{pack_bytes(a.phase, a.under, std::uint8_t{a.awaited})}}
    );
}

void LogLaneDrain::on(const app::LogRec::ProgramFailed& a, const app::LogRec::Head& h) noexcept {
    line_(
        a.kKind,
        h,
        {.a = infra::DecimalText{errc_code(a.why.code)},
         .b = infra::DecimalText{a.why.detail},
         .site = infra::DecimalText{infra::line_of(a.why.site)}}
    );
}

void LogLaneDrain::on(const app::LogRec::ProgramImage& a, const app::LogRec::Head& h) noexcept {
    line_(a.kKind, h, {.a = a.sha.text(), .b = infra::DecimalText{0u}});
}

void LogLaneDrain::on(const app::LogRec::LoadRefused& a, const app::LogRec::Head& h) noexcept {
    append_load_refused(diag_, a, h);
}

static_assert(app::LogRecSink<LogLaneDrain>);

void LogLaneDrain::misrouted(const app::LogRec&) noexcept {
    TASTY_SEAT_BODY(LogLaneDrain);
    misrouted_.add();
}

template <class Lane>
void LogLaneDrain::drain_lane_(
    Lane& lane,
    typename Lane::Consumer& rx,
    LossWatch& watch,
    LogLaneId id
) noexcept {
    for (std::size_t n = 0; n < Lane::kCapacity; ++n) {
        const std::optional<app::LogRec> r = rx.pop();
        if (!r)
            break;
        render(*r);
    }
    voice_losses_(watch.moved(lane.losses().per_kind), id);
}

void LogLaneDrain::drain() noexcept {
    drain_lane_(lane_rt_, rt_rx_, rt_watch_, LogLaneId::Rt);
    if (lane_main_)
        drain_lane_(*lane_main_, main_rx_, main_watch_, LogLaneId::Main);

    if (misrouted_ != voiced_misrouted_) {
        voiced_misrouted_ = misrouted_;
        diag_.appendf(
            "{\"t\":\"drops\",\"src\":\"log_misrouted\",\"n\":%s}",
            misrouted_.text().c_str()
        );
    }
}

void LogLaneDrain::voice_losses_(const LossMoves& moved, LogLaneId lane) noexcept {
    for (std::size_t k = 0; k < moved.size(); ++k) {
        if (!moved[k])
            continue;
        const auto lost = static_cast<app::LogRec::Kind>(k);

        render(
            infra::make<app::LogRec>(
                app::LogRec::RingLoss{.losses = *moved[k], .lost = lost},
                app::LogRec::Head{
                    app::sev_of(app::LogRec::Kind::RingLoss),
                    {},
                    app::log_stamp(app::log_now())
                }
            )
        );
        diag_.appendf(
            "{\"t\":\"drops\",\"src\":\"%s\",\"kind\":%u,\"n\":%u}",
            name(lane),
            static_cast<unsigned>(k),
            *moved[k]
        );
    }
}

}
