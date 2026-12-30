// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <utility>
#include <variant>

#include "rt_setup.h"
#include "infra/prelude.h"
#include "os/kernel_rt.h"
#include "os/vm_compaction.h"
#include "hal/thread_map.h"
#include "infra/seat.h"

namespace mister::fw {

struct SeatEvidence {
    RtSetup sched{};
    RtSetup affinity{};
    RtSetup name{};
    bool spawned = false;
};

struct RtEvidence {
    TASTY_SEAT_EXEMPT(boot);
    RtSetup mem_lock;
    RtSetup trim_pin;
    RtSetup mmap_pin;

    RtSetup cpu_topology;

    RtSetup cpu_coverage;
    long online_cpus = 0;
    RtSetup main_affinity;

    std::array<SeatEvidence, hal::kThreadSeats> seats{};

    RtSetup main_stack_prefault;
    std::size_t main_stack_prefault_bytes = 0;
    std::uint64_t stack_rlimit_bytes = 0;

    RtSetup irq_affinity;

    RtSetup kernel_rt;

    os::KernelRt kernel = os::KernelRt::Unknown;

    os::VmCompaction vm_compaction;
};

enum class ProcessFact : std::uint8_t {
    MemLock,
    TrimPin,
    MmapPin,
    CpuTopology,
    MainAffinity,
    KernelRt,
    MainStackPrefault,
    IrqAffinity,
};

enum class SeatFact : std::uint8_t { Sched, Affinity };

class RtEvidenceRow {
public:
    struct OfSeat {
        SeatFact fact;
        SeatTag seat;
        friend constexpr bool operator==(const OfSeat&, const OfSeat&) noexcept = default;
    };

    constexpr explicit RtEvidenceRow(ProcessFact f) noexcept : row_(f) {}

    constexpr RtEvidenceRow(SeatFact f, SeatTag s) noexcept : row_(OfSeat{f, s}) {}

    [[nodiscard]] constexpr const RtSetup& of(const RtEvidence& ev) const noexcept {
        if (const OfSeat* s = std::get_if<OfSeat>(&row_))
            return of_seat_(ev, *s);
        if (const ProcessFact* f = std::get_if<ProcessFact>(&row_))
            return of_process_(ev, *f);
        std::unreachable();
    }

    [[nodiscard]] constexpr bool expected(const RtEvidence& ev) const noexcept {
        const OfSeat* s = std::get_if<OfSeat>(&row_);
        return !s || ev.seats[hal::row_index(s->seat)].spawned;
    }

    [[nodiscard]] constexpr std::optional<OfSeat> seat_row() const noexcept {
        if (const OfSeat* s = std::get_if<OfSeat>(&row_))
            return *s;
        return std::nullopt;
    }

    [[nodiscard]] constexpr std::optional<ProcessFact> process_fact() const noexcept {
        if (const ProcessFact* f = std::get_if<ProcessFact>(&row_))
            return *f;
        return std::nullopt;
    }

    friend constexpr bool operator==(const RtEvidenceRow&, const RtEvidenceRow&) noexcept = default;

private:
    using Row = std::variant<ProcessFact, OfSeat>;
    static_assert(std::variant_size_v<Row> == 2, "a row is a process fact or a seat fact");

    static constexpr const RtSetup& of_seat_(const RtEvidence& ev, const OfSeat& s) noexcept {
        const SeatEvidence& seat = ev.seats[hal::row_index(s.seat)];
        switch (s.fact) {
            case SeatFact::Sched:
                return seat.sched;
            case SeatFact::Affinity:
                return seat.affinity;
        }
        std::unreachable();
    }

    static constexpr const RtSetup& of_process_(const RtEvidence& ev, ProcessFact f) noexcept {
        switch (f) {
            case ProcessFact::MemLock:
                return ev.mem_lock;
            case ProcessFact::TrimPin:
                return ev.trim_pin;
            case ProcessFact::MmapPin:
                return ev.mmap_pin;
            case ProcessFact::CpuTopology:
                return ev.cpu_topology;
            case ProcessFact::MainAffinity:
                return ev.main_affinity;
            case ProcessFact::KernelRt:
                return ev.kernel_rt;
            case ProcessFact::MainStackPrefault:
                return ev.main_stack_prefault;
            case ProcessFact::IrqAffinity:
                return ev.irq_affinity;
        }
        std::unreachable();
    }

    Row row_;
};

constexpr RtEvidenceRow process_row(ProcessFact f) noexcept {
    return RtEvidenceRow{f};
}

constexpr RtEvidenceRow sched_row(SeatTag s) noexcept {
    return {SeatFact::Sched, s};
}

constexpr RtEvidenceRow affinity_row(SeatTag s) noexcept {
    return {SeatFact::Affinity, s};
}

inline constexpr std::size_t kRtEvidenceRows = 30;
inline constexpr std::array<RtEvidenceRow, kRtEvidenceRows> kRtEvidenceRowTable{
    process_row(ProcessFact::MemLock),
    process_row(ProcessFact::TrimPin),
    process_row(ProcessFact::MmapPin),
    process_row(ProcessFact::CpuTopology),
    process_row(ProcessFact::MainAffinity),
    affinity_row(SeatTag::Diag),
    affinity_row(SeatTag::Ui),
    sched_row(SeatTag::Diag),
    sched_row(SeatTag::Ui),
    sched_row(SeatTag::Frame),
    affinity_row(SeatTag::Frame),
    sched_row(SeatTag::Input),
    affinity_row(SeatTag::Input),
    sched_row(SeatTag::Prefetch),
    affinity_row(SeatTag::Prefetch),
    sched_row(SeatTag::RT),
    affinity_row(SeatTag::RT),
    process_row(ProcessFact::KernelRt),
    process_row(ProcessFact::MainStackPrefault),
    process_row(ProcessFact::IrqAffinity),
    sched_row(SeatTag::Pcm),
    affinity_row(SeatTag::Pcm),
    sched_row(SeatTag::Io),
    affinity_row(SeatTag::Io),
    sched_row(SeatTag::Capture),
    affinity_row(SeatTag::Capture),
    sched_row(SeatTag::Encode),
    affinity_row(SeatTag::Encode),
    sched_row(SeatTag::RecWrite),
    affinity_row(SeatTag::RecWrite),
};

inline constexpr std::array kRtOkOptionalSeats{
    SeatTag::Launcher,
    SeatTag::HdOsd,
    SeatTag::Connect,
    SeatTag::Nic,
    SeatTag::Api
};

consteval bool rt_evidence_rows_named_once() {
    for (std::size_t i = 0; i < kRtEvidenceRows; ++i) {
        for (std::size_t j = i + 1; j < kRtEvidenceRows; ++j) {
            if (kRtEvidenceRowTable[i] == kRtEvidenceRowTable[j])
                return false;
        }
    }
    return true;
}

static_assert(
    rt_evidence_rows_named_once(),
    "every rt.ok row must name a distinct fact: a duplicate would render one row twice"
);

consteval bool rt_evidence_seats_covered() {
    for (std::size_t i = 0; i < hal::kThreadSeats; ++i) {
        const auto s = static_cast<SeatTag>(i + 1);
        bool optional = false;
        for (const SeatTag o : kRtOkOptionalSeats)
            optional = optional || o == s;
        int rows = 0;
        for (const RtEvidenceRow& r : kRtEvidenceRowTable) {
            if (r == sched_row(s) || r == affinity_row(s))
                ++rows;
        }
        if (rows != (optional ? 0 : 2))
            return false;
    }
    return true;
}

static_assert(
    rt_evidence_seats_covered(),
    "a seat's sched and affinity rows are both in rt.ok, or the seat is optional"
);

static_assert(kRtEvidenceRowTable[15] == sched_row(SeatTag::RT));
static_assert(kRtEvidenceRowTable[16] == affinity_row(SeatTag::RT));
static_assert(kRtEvidenceRowTable[17] == process_row(ProcessFact::KernelRt));
static_assert(kRtEvidenceRowTable[18] == process_row(ProcessFact::MainStackPrefault));
static_assert(kRtEvidenceRowTable[19] == process_row(ProcessFact::IrqAffinity));
static_assert(kRtEvidenceRowTable[20] == sched_row(SeatTag::Pcm));
static_assert(kRtEvidenceRowTable[21] == affinity_row(SeatTag::Pcm));
static_assert(kRtEvidenceRowTable[22] == sched_row(SeatTag::Io));
static_assert(kRtEvidenceRowTable[23] == affinity_row(SeatTag::Io));
static_assert(kRtEvidenceRowTable[24] == sched_row(SeatTag::Capture));
static_assert(kRtEvidenceRowTable[29] == affinity_row(SeatTag::RecWrite));

static_assert(kRtEvidenceRows <= 64, "rt.ok is one 64-bit word: a 65th row has no bit");
inline constexpr std::uint64_t kRtEvidenceAllApplied = kRtEvidenceRows == 64
    ? ~std::uint64_t{0}
    : (std::uint64_t{1} << kRtEvidenceRows) - 1u;

constexpr std::uint64_t rt_evidence_mask(const RtEvidence& ev) noexcept {
    std::uint64_t m = 0;
    for (std::size_t i = 0; i < kRtEvidenceRows; ++i) {
        if (kRtEvidenceRowTable[i].of(ev).applied)
            m |= (std::uint64_t{1} << i);
    }
    return m;
}

constexpr std::uint64_t rt_evidence_expected(const RtEvidence& ev) noexcept {
    std::uint64_t m = 0;
    for (std::size_t i = 0; i < kRtEvidenceRows; ++i) {
        if (kRtEvidenceRowTable[i].expected(ev))
            m |= (std::uint64_t{1} << i);
    }
    return m;
}

constexpr unsigned rt_first_errno(const RtEvidence& ev) noexcept {
    for (std::size_t i = 0; i < kRtEvidenceRows; ++i) {
        if (const int e = kRtEvidenceRowTable[i].of(ev).err; e != 0)
            return static_cast<unsigned>(e);
    }
    return 0;
}

}
