// SPDX-License-Identifier: GPL-3.0-or-later
#include "hal/self_affinity.h"

#include <sched.h>

#include <cerrno>
#include <optional>

#include "hal/thread_map.h"
#include "infra/persist.h"
#include "infra/prelude.h"

namespace mister::hal {

namespace {

thread_local std::optional<os::CpuId> t_last TASTY_PERSIST(proc, hal_placement_last) = std::nullopt;
thread_local std::optional<os::CpuId> t_own TASTY_PERSIST(proc, hal_placement_own) = std::nullopt;

[[nodiscard]] Ex<void> apply_self_affinity(const ::cpu_set_t& set) noexcept {
    if (::sched_setaffinity(0, sizeof set, &set) == 0)
        return {};
    return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
}

}

void adopt_placement(const ThreadMap& m, SeatTag seat) noexcept {
    t_last = max_cpu(m);
    t_own = seat_of(m, seat).cpu;
}

[[nodiscard]] Ex<void> widen_self_affinity() noexcept {

    if (!t_last)
        return unimplemented(ERR_SITE());
    const ::cpu_set_t set = os::cpu_set_through(*t_last);
    return apply_self_affinity(set);
}

[[nodiscard]] Ex<void> restore_self_affinity() noexcept {
    if (!t_own)
        return unimplemented(ERR_SITE());
    const ::cpu_set_t set = os::cpu_set_of(*t_own);
    return apply_self_affinity(set);
}

}
