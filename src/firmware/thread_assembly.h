// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <pthread.h>

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "rt_evidence.h"
#include "rt_setup.h"
#include "seat_outcomes.h"
#include "seat_set.h"
#include "seat_stops.h"
#include "hal/thread_map.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/opt_ref.h"
#include "infra/xthread/telemetry.h"
#include "infra/xthread/park_wake.h"
#include "infra/xthread/wake_flag.h"
#include "infra/seat.h"
#include "infra/seat_set.h"
#include "os/kernel_tid.h"

namespace mister::infra::xthread {
class DiagLog;
}

namespace mister::app {
class CmdFifo;
class MglPump;
class VideoPump;
}

namespace mister::fw {

struct SeatBirth {
    os::KernelTid tid{};
    RtSetup name{};
    RtSetup affinity{};
};

struct RtSpawn {
    enum class Stage : std::uint8_t { NotCreated, CreatedUnpublished, Live };
    Stage stage = Stage::NotCreated;
    std::optional<Error> failure{};

    [[nodiscard]] constexpr bool live() const noexcept { return stage == Stage::Live; }

    [[nodiscard]] constexpr bool join_owed() const noexcept {
        return stage == Stage::CreatedUnpublished;
    }
};

inline constexpr int kRtPublishSpins = 200'000;

struct RtPublishWait {
    int spins = kRtPublishSpins;
};

inline constexpr RtPublishWait kShippingRtPublish{};

class ThreadAssembly {
    TASTY_SEAT_EXEMPT(boot);

public:
    ThreadAssembly(
        const hal::ThreadMap& threads,
        RtEvidence& boot,
        xthread::WakeRef<SeatTag::Main> main_wake,
        SeatOutcomes& outcomes,
        xthread::WakeFlag& quiescing,
        xthread::DiagLog& diag_log,
        SeatStops& stops,
        SeatContract contract = SeatContract::Declared,
        RtPublishWait rt_publish = kShippingRtPublish
    ) noexcept;

    ThreadAssembly(
        const hal::ThreadMap&,
        RtEvidence&&,
        xthread::WakeRef<SeatTag::Main>,
        SeatOutcomes&,
        xthread::WakeFlag&,
        xthread::DiagLog&,
        SeatStops&,
        SeatContract = SeatContract::Declared,
        RtPublishWait = kShippingRtPublish
    ) = delete;
    ~ThreadAssembly();

    ThreadAssembly(const ThreadAssembly&) = delete;
    ThreadAssembly& operator=(const ThreadAssembly&) = delete;

    xthread::DiagLog& diag_log() noexcept { return diag_log_; }

    using SeatMains = MainSlots;

    [[nodiscard]] Ex<void> spawn(RtMode mode, const SeatMains& mains);

    [[nodiscard]] bool any_live() const noexcept;

    [[nodiscard]] RtSpawn spawn_rt(RtMode mode, app::RtMain& rt);

    xthread::WakeFlag& main_wake() noexcept { return main_wake_; }

    [[nodiscard]] bool rt_exited() const noexcept { return outcomes_.rt_exited(); }

    [[nodiscard]] Ex<void> join_rt_within(std::chrono::nanoseconds deadline);
    [[nodiscard]] Ex<void> join_io_within(std::chrono::nanoseconds deadline);

    [[nodiscard]] Ex<void> stop_and_join_rt(std::chrono::nanoseconds deadline);

    [[nodiscard]] Ex<void> rt_result() const noexcept { return outcomes_.rt_result(); }

    struct StopBudget {
        std::chrono::nanoseconds rt;
        std::chrono::nanoseconds io;
        std::chrono::nanoseconds tail;
    };

    void stop() noexcept;
    [[nodiscard]] Ex<void> join();
    [[nodiscard]] Ex<void> join(StopBudget budget);

    void stop_join_or_exit() noexcept;
    void stop_join_or_exit(StopBudget budget) noexcept;

    void mark_quiescing() noexcept;

    const RtEvidence& evidence() const noexcept { return ev_; }

    [[nodiscard]] std::optional<os::KernelTid> tid(SeatTag s) const noexcept {
        const auto& cell = seats_[hal::row_index(s)].birth;
        if (!cell.generation().held())
            return std::nullopt;
        const auto record = cell.sample();
        if (!record)
            return std::nullopt;
        return record.value.tid;
    }

    [[nodiscard]] bool live(SeatTag s) const noexcept { return seats_[hal::row_index(s)].live; }

    [[nodiscard]] infra::SeatSet poisoned() const noexcept { return poisoned_; }

    [[nodiscard]] bool has_io_seat() const noexcept { return mains_.get<svc::IoMain>() != nullptr; }

private:
    [[nodiscard]] SeatBirth adopt_seat(SeatTag s) noexcept;

    void collect_births_() noexcept;

    static std::array<char, hal::kCommNameMax + 1> process_comm_() noexcept;

    template <class Row>
    static void* trampoline(void* self);

    struct SeatTable;

    [[noreturn]] void exit_seats_live_() const noexcept;

    MainSlots mains_{};

    SeatContract contract_ = SeatContract::Declared;

    RtPublishWait rt_publish_{};

    [[nodiscard]] Ex<void> check_presence_() const noexcept;

    RtEvidence& ev_;
    const hal::ThreadMap& threads_;

    std::array<char, hal::kCommNameMax + 1> comm_prefix_ = process_comm_();

    struct LiveSeat {
        pthread_t handle{};
        bool live = false;
        xthread::Telemetry<SeatBirth> birth{};
    };

    std::array<LiveSeat, hal::kThreadSeats> seats_{};
    infra::SeatSet poisoned_{};
    xthread::WakeFlag& main_wake_;

    xthread::DiagLog& diag_log_;
    SeatStops& stops_;
    xthread::WakeFlag& quiescing_;

    SeatOutcomes& outcomes_;

    void publish_evidence_() noexcept;
};

}
