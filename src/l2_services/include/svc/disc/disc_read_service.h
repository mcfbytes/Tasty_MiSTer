// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>
#include <utility>

#include "infra/wrapping.h"
#include "infra/xthread/counter.h"
#include "infra/error.h"
#include "infra/xthread/loan_channel.h"
#include "infra/xthread/park_wake.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/types.h"
#include "infra/xthread/telemetry.h"
#include "svc/disc/disc_counters.h"
#include "svc/disc/disc_geometry.h"
#include "svc/disc/disc_rules.h"
#include "svc/disc/disc_mount_slot.h"
#include "svc/disc/disc_mounter.h"
#include "svc/disc/disc_read_slot.h"
#include "svc/disc/disc_reader.h"
#include "svc/disc/disc_take.h"
#include "svc/io_coworker.h"

namespace mister::svc::disc {

class DiscReadService final : public IIoCoworker {
    TASTY_SEAT_MEDIATOR(RT, Io);

public:
    using Chan = xthread::LoanChannel<DiscReadSlot, kDiscReadDepth, SeatTag::RT, SeatTag::Io>;
    using Loan = Chan::Loan;
    using MountChan = xthread::
        LoanChannel<DiscMountSlot, kDiscMountDepth, SeatTag::RT, SeatTag::Io>;
    using GeomCell = xthread::Telemetry<DiscGeometry, SeatTag::Io>;
    using CountCell = xthread::Telemetry<DiscCounters, SeatTag::Io>;

    struct Wiring {
        GeomCell& geometry;
        CountCell& counters;
        infra::OptRef<IDiscReader> reader{};
        infra::OptRef<IDiscMounter> mounter{};
    };

    explicit DiscReadService(const Wiring& w) noexcept;

    DiscReadService(xthread::WakeRef<SeatTag::Io> io_wake, const Wiring& w) noexcept;

    void set_generation(DiscMountGen g) noexcept;

    [[nodiscard]] DiscMountGen generation() const noexcept { return gen_; }

    [[nodiscard]] DiscArm arm_mount(
        DiscOp op,
        infra::OptRef<const CuePolicy> policy,
        std::string_view path,
        infra::OptRef<const IDiscRules> rules = {}
    ) noexcept;

    void release() noexcept;

    [[nodiscard]] DiscMountState mount_state() noexcept;

    [[nodiscard]] std::optional<Error> mount_fault() const noexcept;

    [[nodiscard]] const DiscGeometry& geometry() noexcept;
    [[nodiscard]] const DiscCounters& counters() noexcept;

    [[nodiscard]] DiscTake take(DiscAsk ask, std::span<std::byte> dst) noexcept;

    void hint(DiscAsk ask) noexcept;

    [[nodiscard]] std::uint32_t not_resident() const noexcept { return not_resident_.get(); }

    [[nodiscard]] std::uint32_t evictions() const noexcept { return evictions_.get(); }

    [[nodiscard]] std::uint32_t stale_drops() const noexcept { return stale_drops_.get(); }

    [[nodiscard]] std::uint32_t refusals() const noexcept { return refusals_.get(); }

    [[nodiscard]] std::uint32_t reads() const noexcept { return reads_.get(); }

    [[nodiscard]] std::uint32_t read_errors() const noexcept { return read_errors_.get(); }

    [[nodiscard]] std::optional<Error> last_read_fault() const noexcept { return last_read_fault_; }

    void serve() noexcept override;
    [[nodiscard]] bool idle() const noexcept override;

    void serve_on_io(DiscReadSlot& s) noexcept;

    void pump_on_caller() noexcept;

    [[nodiscard]] Chan& channel_for_test() noexcept { return chan_; }

private:
    void drain_() noexcept;
    [[nodiscard]] bool issue_(DiscAsk ask) noexcept;
    [[nodiscard]] bool evict_oldest_resident_() noexcept;
    [[nodiscard]] bool in_flight_(DiscAsk ask) const noexcept;
    void serve_(DiscReadSlot& s) noexcept;

    [[nodiscard]] bool same_request_(DiscOp op, std::string_view path) const noexcept;
    void poll_mounts_() noexcept;
    void serve_mounts_io_() noexcept;
    void serve_all_() noexcept;

    [[nodiscard]] bool try_send_release_() noexcept;

    Chan chan_;
    MountChan mounts_;
    GeomCell& geom_cell_;
    CountCell& count_cell_;
    GeomCell::Reader geom_rd_{};
    CountCell::Reader count_rd_{};
    DiscGeometry geom_{};
    DiscCounters count_{};
    infra::OptRef<IDiscReader> reader_;
    infra::OptRef<IDiscMounter> mounter_;

    FixedStr<kDiscPathCap, StrFit::Reject> armed_path_{};
    DiscOp armed_op_ = DiscOp::Mount;
    DiscMountState mount_state_ = DiscMountState::Idle;
    bool mount_live_ = false;
    std::optional<Error> mount_fault_{};

    bool release_pending_ = false;
    DiscMountGen release_gen_{};

    struct Arrival {
        TASTY_SEAT_RESIDENT(RT);
        std::uint32_t v = 0;

        [[nodiscard]] constexpr Arrival next() const noexcept {
            return Arrival{infra::wrapping_add(v, 1u)};
        }

        [[nodiscard]] constexpr bool before(Arrival other, Arrival now) const noexcept {
            return infra::wrapping_sub(now.v, v) > infra::wrapping_sub(now.v, other.v);
        }
    };

    class Resident {
        TASTY_SEAT_RESIDENT(RT);

    public:
        [[nodiscard]] bool held() const noexcept { return static_cast<bool>(loan_); }

        void place(Loan l, Arrival arrival) noexcept {
            loan_ = std::move(l);
            arrival_ = arrival;
        }

        void drop() noexcept {
            loan_ = Loan{};
            arrival_ = Arrival{};
        }

        [[nodiscard]] const DiscReadSlot& read() const noexcept { return *loan_; }

        [[nodiscard]] bool matches(DiscAsk ask) const noexcept {
            return loan_ && read().ask() == ask;
        }

        [[nodiscard]] bool older_than(const Resident& other, Arrival now) const noexcept {
            return arrival_.before(other.arrival_, now);
        }

    private:
        Loan loan_{};
        Arrival arrival_{};
    };

    std::array<Resident, kDiscReadDepth> resident_{};
    Arrival arrivals_{};

    std::array<std::optional<DiscAsk>, kDiscReadDepth> inflight_{};
    DiscMountGen gen_{};
    std::optional<Error> last_read_fault_{};
    xthread::Counter not_resident_, stale_drops_, refusals_, reads_, read_errors_, evictions_;
};

}
