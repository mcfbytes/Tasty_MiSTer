// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <limits>

#include "infra/json_name.h"
#include "infra/json_out.h"
#include "infra/message_sum.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/serial.h"
#include "infra/xthread/diag_log.h"
#include "reactor/round_trace.h"
#include "reactor/types.h"

namespace mister::fw {

struct DiagSeq {
    std::uint32_t v = 0;
    using serial_rule = infra::serial::ThroughZero<std::uint32_t>;

    [[nodiscard]] constexpr DiagSeq next() const noexcept { return infra::serial::next(*this); }

    constexpr void open_record(infra::JsonOut& o, infra::JsonName key) const noexcept {
        o.begin_record(key, v);
    }

    friend constexpr bool operator==(DiagSeq, DiagSeq) = default;
};

class RoundTraceVoice {
    TASTY_SEAT_RESIDENT(Diag);

public:
    RoundTraceVoice(xthread::DiagLog& diag, reactor::RoundTraceLane& lane) noexcept;

    RoundTraceVoice(const RoundTraceVoice&) = delete;
    RoundTraceVoice& operator=(const RoundTraceVoice&) = delete;

    void drain(DiagSeq seq) noexcept;

    void voice_drops() noexcept;

    void on(const reactor::RoundTrace::SlowSteady& a) noexcept;
    void on(const reactor::RoundTrace::SlowLifecycle& a) noexcept;
    void misrouted(const reactor::RoundTrace& r) noexcept;

    static constexpr std::chrono::seconds kTraceWindow{1};

    struct TraceBytes {
        std::uint64_t v = 0;

        [[nodiscard]] constexpr TraceBytes plus(std::size_t line) const noexcept {
            return TraceBytes{v + line};
        }

        friend constexpr auto operator<=>(TraceBytes, TraceBytes) = default;
    };

    static constexpr TraceBytes kTraceBytesPerProcess{std::uint64_t{4} << 20};

    void preload_trace_bytes(TraceBytes spent) noexcept { bytes_ = spent; }

    void preload_trace_window(reactor::MonoInstant start) noexcept { window_ = start; }

private:
    void render_(reactor::RoundTrace::Kind k, const reactor::RoundTrace::Round& r) noexcept;

    struct TraceDrops {
        std::uint32_t drops = 0;
        std::uint32_t voiced_drops = 0;

        [[nodiscard]] constexpr TraceDrops added() const noexcept {
            if (drops == std::numeric_limits<std::uint32_t>::max())
                return *this;
            return TraceDrops{drops + 1u, voiced_drops};
        }

        [[nodiscard]] constexpr bool moved() const noexcept { return drops != voiced_drops; }

        [[nodiscard]] constexpr TraceDrops voiced() const noexcept {
            return TraceDrops{drops, drops};
        }
    };

    struct TraceKindDrops {
        TraceDrops lane{};
        TraceDrops budget{};
        TraceDrops cap{};
    };

    static constexpr std::array kTraceKinds{
        reactor::RoundTrace::Kind::SlowSteady,
        reactor::RoundTrace::Kind::SlowLifecycle
    };
    static_assert(kTraceKinds.size() == reactor::RoundTraceLane::kKinds, "every kind voiced");

    void voice_(const char* src, reactor::RoundTrace::Kind k, TraceDrops d) noexcept;

    struct TraceLines {
        std::uint32_t v = 0;

        [[nodiscard]] constexpr TraceLines next() const noexcept { return TraceLines{v + 1u}; }

        friend constexpr auto operator<=>(TraceLines, TraceLines) = default;
    };

    static constexpr TraceLines kTraceLinesPerWindow{16};

    xthread::DiagLog& diag_;
    reactor::RoundTraceLane& lane_;
    reactor::RoundTraceLane::Consumer rx_;
    reactor::MonoInstant window_{};
    TraceLines spent_{};
    TraceBytes bytes_{};
    std::array<TraceKindDrops, reactor::RoundTraceLane::kKinds> drops_{};
    TraceDrops misroutes_{};
    DiagSeq seq_{};
};

}
