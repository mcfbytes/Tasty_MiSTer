// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/event.h"
#include "infra/decimal_text.h"
#include "infra/xthread/diag_log.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/serial.h"
#include "infra/tally.h"

namespace mister::ui {

struct TraceSeq {
    std::uint32_t v = 0;
    using serial_rule = infra::serial::ThroughZero<std::uint32_t>;

    [[nodiscard]] constexpr TraceSeq next() const noexcept { return infra::serial::next(*this); }

    [[nodiscard]] constexpr infra::DecimalText text() const noexcept {
        return infra::DecimalText{v};
    }

    friend constexpr bool operator==(TraceSeq, TraceSeq) = default;
};

class EventTrace {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr std::uint32_t kMaxPerSec = 64;

    EventTrace(app::EventQueue<SeatTag::RT>& rt, app::EventQueue<SeatTag::Main>& main) noexcept
        : rt_(&rt),
          main_(main) {}

    explicit EventTrace(app::EventQueue<SeatTag::RT>& rt) noexcept : rt_(&rt) {}

    void lane(SeatTag from) noexcept { lane_ = from; }

    [[nodiscard]] Ex<void> open(const char* path) noexcept { return log_.open(path); }

    void set_echo_stderr(bool on) noexcept { log_.set_echo_stderr(on); }

    void record(const app::Event::CoreLoaded& a, const app::Event::Head& h) noexcept;
    void record(const app::Event::SessionFailed& a, const app::Event::Head& h) noexcept;
    void record(const app::Event::SdActivity& a, const app::Event::Head& h) noexcept;
    void record(const app::Event::InfoRequest& a, const app::Event::Head& h) noexcept;
    void record(const app::Event::ProgressUpdate& a, const app::Event::Head& h) noexcept;
    void record(const app::Event::RequestRefused& a, const app::Event::Head& h) noexcept;
    void record(const app::Event::ConfStrOnlySession& a, const app::Event::Head& h) noexcept;
    void record(const app::Event::SessionAdvisory& a, const app::Event::Head& h) noexcept;
    void record(const app::Event::SessionEnded& a, const app::Event::Head& h) noexcept;
    void record(const app::Event::RamImageDeclined& a, const app::Event::Head& h) noexcept;
    void record(const app::Event::RequestDone& a, const app::Event::Head& h) noexcept;
    void record(const app::Event::MountRefused& a, const app::Event::Head& h) noexcept;
    void record(const app::Event::LoadForecast& a, const app::Event::Head& h) noexcept;
    void record(const app::Event::SettingWritten& a, const app::Event::Head& h) noexcept;
    void record(const app::Event::HostEdited& a, const app::Event::Head& h) noexcept;
    void record(const app::Event::TrialAnswered& a, const app::Event::Head& h) noexcept;
    void record(const app::Event::RescueAnswered& a, const app::Event::Head& h) noexcept;

    void record_misrouted() noexcept;

    std::uint32_t records() const noexcept { return seq_.v; }

    infra::Tally suppressed() const noexcept { return suppressed_; }

private:
    [[nodiscard]] bool admit_() noexcept;

    void write_(
        const char* name,
        const char* fields,
        app::Event::Kind k,
        const app::Event::Head& h
    ) noexcept;

    app::EventQueue<SeatTag::RT>* rt_;
    infra::OptRef<app::EventQueue<SeatTag::Main>> main_{};
    SeatTag lane_ = SeatTag::RT;
    xthread::DiagLog log_;
    TraceSeq seq_{};
    infra::Tally suppressed_{};
    std::uint32_t window_count_ = 0;
    std::int64_t window_start_ns_ = 0;
};

}
