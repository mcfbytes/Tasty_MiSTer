// SPDX-License-Identifier: GPL-3.0-or-later
#include "thread_assembly.h"

#include "assembly.h"
#include "wedge_record.h"
#include "infra/posix_compat.h"

#include "infra/seat_role.h"

#include <pthread.h>
#include <sched.h>
#include <sys/prctl.h>
#include <unistd.h>

#include <array>
#include <cerrno>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <ctime>
#include <optional>
#include <span>
#include <string_view>

#include "app/capture/capture_main.h"
#include "app/api/api_main.h"
#include "app/connect/connect_main.h"
#include "app/capture/encode_main.h"
#include "app/hd/hd_osd_main.h"
#include "app/input/input_build.h"
#include "app/input/input_main.h"
#include "app/launcher/launcher_main.h"
#include "app/pcm/pcm_main.h"
#include "app/capture/rec_write_main.h"
#include "app/rt_main.h"
#include "app/video_pump.h"
#include "svc/nic_main.h"
#include "infra/prelude.h"
#include "os/clock.h"
#include "os/delay.h"
#include "os/kernel_tid.h"
#include "os/stop_set.h"
#include "os/timer_slack.h"
#include "os/timespec.h"
#include "os/types.h"
#include "reactor/frame_main.h"
#include "rt_evidence.h"
#include "rt_setup.h"
#include "svc/disc/chd_prefetch.h"
#include "svc/io_main.h"
#include "svc/disc/prefetch_main.h"

namespace mister::fw {

namespace {

constexpr std::chrono::milliseconds kOneMilli{1};

struct SpawnOutcome {
    Ex<pthread_t> handle{};
    RtSetup sched{};
};

[[nodiscard]] SpawnOutcome spawn_seat(
    const hal::ThreadRole& r,
    void* (*fn)(void*),
    void* arg,
    RtMode mode
) {
    pthread_attr_t attr;
    if (const int rc = ::pthread_attr_init(&attr); rc != 0) {
        return {std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), rc)), RtSetup{}};
    }
    pthread_t handle{};
    (void)::pthread_attr_setstacksize(&attr, r.seat_policy.stack_bytes.bytes());
    cpu_set_t set = os::cpu_set_of(r.cpu);
    (void)infra::pthread_attr_setaffinity_np(&attr, sizeof set, &set);
    (void)::pthread_attr_setinheritsched(&attr, PTHREAD_EXPLICIT_SCHED);
    (void)::pthread_attr_setschedpolicy(
        &attr,
        r.seat_policy.policy == hal::SchedPolicy::Fifo ? SCHED_FIFO : SCHED_OTHER
    );
    sched_param sp{};
    sp.sched_priority = r.seat_policy.prio;
    (void)::pthread_attr_setschedparam(&attr, &sp);

    int rc = ::pthread_create(&handle, &attr, fn, arg);
    if (rc == 0) {
        (void)::pthread_attr_destroy(&attr);
        return {handle, RtSetup{true, 0}};
    }
    const RtSetup sched{false, rc};
    if (mode == RtMode::Required) {
        (void)::pthread_attr_destroy(&attr);
        return {std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), rc)), sched};
    }

    (void)::pthread_attr_setinheritsched(&attr, PTHREAD_INHERIT_SCHED);
    rc = ::pthread_create(&handle, &attr, fn, arg);
    if (rc == 0) {
        (void)::pthread_attr_destroy(&attr);
        return {handle, sched};
    }

    CPU_ZERO(&set);
    for (long c = 0; c < static_cast<long>(CPU_SETSIZE); ++c) {
        CPU_SET(static_cast<std::size_t>(c), &set);
    }
    (void)infra::pthread_attr_setaffinity_np(&attr, sizeof set, &set);
    rc = ::pthread_create(&handle, &attr, fn, arg);
    (void)::pthread_attr_destroy(&attr);
    if (rc != 0)
        return {std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), rc)), sched};
    return {handle, sched};
}

template <class Ready>
[[nodiscard]] Ex<void> await_published(Ready ready, RtPublishWait wait) {
    constexpr int kSleepEveryMask = 0x3FF;
    for (int spins = 0; spins < wait.spins; ++spins) {
        if (ready())
            return {};
        (void)::sched_yield();
        if ((spins & kSleepEveryMask) == kSleepEveryMask)
            os::sleep_for(kOneMilli);
    }
    return std::unexpected(Error{Errc::timeout, ERR_SITE(), 0});
}

}

struct ThreadAssembly::SeatTable {
    struct Entry {
        void* (*body)(void*) = nullptr;
    };

    using Entries = std::array<Entry, hal::kThreadSeats>;

    template <class... Rows>
    static consteval Entries make(SeatList<Rows...>) {
        Entries t{};
        ((t[seat_index(Rows::seat)] = Entry{&ThreadAssembly::trampoline<Rows>}), ...);
        return t;
    }

    static const Entries kSeatEntries;

    static const Entry& of(SeatTag s) noexcept { return kSeatEntries[seat_index(s)]; }
};

constexpr ThreadAssembly::SeatTable::Entries
    ThreadAssembly::SeatTable::kSeatEntries = ThreadAssembly::SeatTable::make(SeatMainList{});

consteval bool rt_ok_optional_seats_are_config_dependent() {
    for (const SeatTag s : kRtOkOptionalSeats) {
        if (presence_of(s) != Presence::ConfigDependent)
            return false;
    }
    return true;
}

static_assert(
    rt_ok_optional_seats_are_config_dependent(),
    "kRtOkOptionalSeats is a subset of the ConfigDependent rows: a Required seat "
    "always spawns, so it keeps both its rt.ok rows"
);

ThreadAssembly::ThreadAssembly(
    const hal::ThreadMap& threads,
    RtEvidence& boot,
    xthread::WakeFlag& main_wake,
    SeatOutcomes& outcomes,
    xthread::WakeFlag& quiescing,
    xthread::DiagLog& diag_log,
    SeatContract contract,
    RtPublishWait rt_publish
) noexcept
    : contract_(contract),
      rt_publish_(rt_publish),
      ev_(boot),
      threads_(threads),
      main_wake_(main_wake),
      diag_log_(diag_log),
      quiescing_(quiescing),
      outcomes_(outcomes) {}

void ThreadAssembly::publish_evidence_() noexcept {
    outcomes_.evidence.publish(ev_);
}

bool ThreadAssembly::any_live() const noexcept {
    for (const LiveSeat& seat : seats_) {
        if (seat.live)
            return true;
    }
    return false;
}

ThreadAssembly::~ThreadAssembly() {
    stop_join_or_exit();
}

namespace {
constexpr ThreadAssembly::StopBudget kShippingBudget{
    .rt = kRtStopDeadlineNs,
    .io = kIoStopDeadlineNs,
    .tail = kTailStopDeadlineNs
};
}

void ThreadAssembly::stop_join_or_exit() noexcept {
    stop_join_or_exit(kShippingBudget);
}

void ThreadAssembly::stop_join_or_exit(StopBudget budget) noexcept {
    if (!any_live())
        return;
    stop();
    (void)join(budget);
    if (any_live())
        exit_seats_live_();
}

void ThreadAssembly::exit_seats_live_() const noexcept {
    for (const SeatTag s : kJoinOrder) {
        if (!seats_[seat_index(s)].live)
            continue;
        infra::JsonOut out;
        to_json(
            out,
            WedgeRecord{.seat = s, .tid = tid(s), .at = WedgeAt::Teardown, .exit = ExitCode::Wedged}
        );

        const std::string_view line = out.take_line();
        const auto w = ::write(STDERR_FILENO, line.data(), line.size());
        (void)w;
    }
    ::_exit(kRtWedgeExitStatus);
}

std::array<char, hal::kCommNameMax + 1> ThreadAssembly::process_comm_() noexcept {
    std::array<char, hal::kCommNameMax + 1> out{};
    if (::prctl(PR_GET_NAME, out.data(), 0, 0, 0) != 0)
        out.fill('\0');
    return out;
}

SeatBirth ThreadAssembly::adopt_seat(SeatTag s) noexcept {
    os::block_stop_signals();
    const hal::ThreadRole& r = hal::seat_of(threads_, s);

    const hal::CommName comm = hal::comm_name(comm_prefix_.data(), seat_role(s));
    const int nrc = ::pthread_setname_np(::pthread_self(), comm.text.data());
    SeatBirth birth{.tid = os::KernelTid::current()};
    birth.name = RtSetup{nrc == 0, nrc};

    if (r.seat_policy.spawn == hal::SpawnKind::PromoteInPlace) {
        birth.affinity = pin_current_cpu(r.cpu);
    } else {
        birth.affinity = confirm_current_cpu(r.cpu);
    }

    hal::adopt_placement(threads_, s);
    (void)adopt_seat_tag(s);
    return birth;
}

void ThreadAssembly::collect_births_() noexcept {
    for (std::size_t i = 0; i < hal::kThreadSeats; ++i) {
        if (!seats_[i].live)
            continue;
        if (const auto birth = seats_[i].birth.sample(); birth) {
            ev_.seats[i].name = birth.value.name;
            ev_.seats[i].affinity = birth.value.affinity;
        }
    }
}

template <class Row>
void ThreadAssembly::stop_one_() noexcept {
    if (auto* m = mains_.get<typename Row::Main>(); m != nullptr)
        m->stop();
}

template <class... Rows>
void ThreadAssembly::stop_seat_(SeatTag s, SeatList<Rows...>) noexcept {
    ((Rows::seat == s ? stop_one_<Rows>() : void()), ...);
}

void ThreadAssembly::stop_bound_(SeatTag s) noexcept {
    stop_seat_(s, SeatMainList{});
}

template <class Row>
void* ThreadAssembly::trampoline(void* self) {
    using M = typename Row::Main;
    static_assert(xthread::SeatBody<M>);
    constexpr SeatTag s = Row::seat;
    auto* a = static_cast<ThreadAssembly*>(self);
    a->seats_[hal::row_index(s)].birth.publish(a->adopt_seat(s));
    a->mains_.get<M>()->start();
    if constexpr (s == SeatTag::RT) {

        RtOutcome outcome{};
        if (const Ex<void> result = a->mains_.get<M>()->result(); !result) {
            outcome.failure = result.error();
        }
        a->outcomes_.rt_exit.publish(outcome);
        a->main_wake_.request();
    }
    return nullptr;
}

Ex<void> ThreadAssembly::check_presence_() const noexcept {
    const SeatTag missing = first_absent_seat(
        [this](SeatTag s) noexcept { return mains_.bound(s); },
        contract_
    );
    if (missing == SeatTag::Unbound)
        return {};
    return std::unexpected(
        Error{Errc::seat_absent, ERR_SITE(), infra::seat::detail::tag_detail(missing)}
    );
}

Ex<void> ThreadAssembly::spawn(RtMode mode, const SeatMains& mains) {

    mains_ = mains;

    if (auto present = check_presence_(); !present)
        return present;

    publish_evidence_();

    for (const SeatTag s : std::span(kSpawnOrder).first(kSpawnOrder.size() - 1)) {
        if (mains_.bound(s)) {
            const std::size_t i = seat_index(s);
            SpawnOutcome
                spawned = spawn_seat(hal::seat_of(threads_, s), SeatTable::of(s).body, this, mode);
            ev_.seats[i].sched = spawned.sched;
            if (!spawned.handle)
                return std::unexpected(spawned.handle.error());
            seats_[i].handle = *spawned.handle;
            seats_[i].live = true;
        }
    }

    if (auto p = await_published(
            [this] {
                for (std::size_t i = 0; i < seats_.size(); ++i) {
                    if (seats_[i].live && !seats_[i].birth.generation().held())
                        return false;
                }
                return true;
            },
            kShippingRtPublish
        );
        !p) {
        return p;
    }
    collect_births_();
    publish_evidence_();
    return {};
}

RtSpawn ThreadAssembly::spawn_rt(RtMode mode, app::RtMain& rt) {

    mains_.bind(&rt);
    const std::size_t i = seat_index(SeatTag::RT);

    if (auto s = os::set_timer_slack(os::kMinTimerSlack); !s) {
        return {.stage = RtSpawn::Stage::NotCreated, .failure = s.error()};
    }
    SpawnOutcome spawned = spawn_seat(
        hal::seat_of(threads_, SeatTag::RT),
        SeatTable::of(SeatTag::RT).body,
        this,
        mode
    );
    [[maybe_unused]] Ex<void> restored = os::restore_default_timer_slack();
    ev_.seats[i].sched = spawned.sched;
    if (!spawned.handle) {
        return {.stage = RtSpawn::Stage::NotCreated, .failure = spawned.handle.error()};
    }
    seats_[i].handle = *spawned.handle;
    seats_[i].live = true;

    if (auto p = await_published([this] { return tid(SeatTag::RT).has_value(); }, rt_publish_);
        !p) {
        return {.stage = RtSpawn::Stage::CreatedUnpublished, .failure = p.error()};
    }
    collect_births_();
    publish_evidence_();
    return {.stage = RtSpawn::Stage::Live, .failure = std::nullopt};
}

namespace {

int join_within(pthread_t thread, const timespec& abs) noexcept {
    return ::pthread_clockjoin_np(thread, nullptr, CLOCK_MONOTONIC, &abs);
}

timespec deadline_from_now(std::chrono::nanoseconds deadline) noexcept {
    return os::to_timespec(os::since_boot(os::steady_now() + deadline));
}

Error join_timeout(infra::ErrorSite at, std::chrono::nanoseconds deadline) noexcept {
    return Error{
        Errc::timeout,
        at,
        static_cast<std::uint32_t>(
            std::chrono::duration_cast<std::chrono::milliseconds>(deadline).count()
        )
    };
}

}

Ex<void> ThreadAssembly::join_rt_within(std::chrono::nanoseconds deadline) {
    const std::size_t i = seat_index(SeatTag::RT);
    if (!seats_[i].live)
        return {};
    const int rc = join_within(seats_[i].handle, deadline_from_now(deadline));
    if (rc == ETIMEDOUT)
        return std::unexpected(join_timeout(ERR_SITE(), deadline));
    if (rc != 0)
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), rc));
    seats_[i].live = false;
    return {};
}

Ex<void> ThreadAssembly::join_io_within(std::chrono::nanoseconds deadline) {
    const std::size_t i = seat_index(SeatTag::Io);
    if (!seats_[i].live)
        return {};
    const int rc = join_within(seats_[i].handle, deadline_from_now(deadline));
    if (rc == ETIMEDOUT)
        return std::unexpected(join_timeout(ERR_SITE(), deadline));
    if (rc != 0)
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), rc));
    seats_[i].live = false;
    return {};
}

Ex<void> ThreadAssembly::stop_and_join_rt(std::chrono::nanoseconds deadline) {
    if (!seats_[seat_index(SeatTag::RT)].live)
        return {};
    const auto hard = std::chrono::steady_clock::now() + deadline;
    for (;;) {

        mains_.get<app::RtMain>()->stop();
        std::chrono::nanoseconds rem = hard - std::chrono::steady_clock::now();
        if (rem <= std::chrono::nanoseconds::zero())
            return join_rt_within(std::chrono::nanoseconds::zero());
        if (rem > kRtJoinSliceNs)
            rem = kRtJoinSliceNs;
        if (auto r = join_rt_within(rem); r)
            return r;
        else if (r.error().code != Errc::timeout)
            return r;
    }
}

void ThreadAssembly::stop() noexcept {

    for (const SeatTag s : kStopOrder) {
        if (s == SeatTag::RT && !seats_[seat_index(s)].live)
            continue;
        stop_bound_(s);
    }
}

void ThreadAssembly::mark_quiescing() noexcept {

    quiescing_.request();
}

Ex<void> ThreadAssembly::join() {
    return join(kShippingBudget);
}

Ex<void> ThreadAssembly::join(StopBudget budget) {

    static_assert(kJoinOrder[0] == SeatTag::RT && kJoinOrder[1] == SeatTag::Io);
    if (seats_[seat_index(SeatTag::RT)].live) {

        if (auto r = stop_and_join_rt(budget.rt); !r)
            return r;
    }

    Ex<void> err{};
    if (seats_[seat_index(SeatTag::Io)].live && !poisoned_.contains(SeatTag::Io)) {
        if (auto r = join_io_within(budget.io); !r) {

            if (r.error().code == Errc::timeout)
                poisoned_.insert(SeatTag::Io);
            err = std::unexpected(r.error());
        }
    }

    const timespec stopped_deadline = deadline_from_now(budget.tail);
    for (const SeatTag s : std::span(kJoinOrder).subspan(2)) {

        const bool drained = drains_after_join(kStopAfterJoinOf, s);
        if (drained)
            stop_bound_(s);
        const std::size_t i = seat_index(s);
        if (!seats_[i].live || poisoned_.contains(s))
            continue;
        const timespec deadline = drained ? deadline_from_now(budget.tail) : stopped_deadline;
        if (const int rc = join_within(seats_[i].handle, deadline); rc != 0) {

            if (rc == ETIMEDOUT)
                poisoned_.insert(s);
            if (err) {
                err = std::unexpected(
                    rc == ETIMEDOUT ? join_timeout(ERR_SITE(), budget.tail)
                                    : infra::errno_error(Errc::os, ERR_SITE(), rc)
                );
            }
            continue;
        }
        seats_[i].live = false;
    }

    return err;
}

}
