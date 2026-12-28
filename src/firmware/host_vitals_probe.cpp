// SPDX-License-Identifier: GPL-3.0-or-later
#include "host_vitals_probe.h"

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

#include "infra/seat_owner_diag.h"
#include "infra/seat_owner_ui.h"
#include "infra/xthread/demand_status.h"
#include "os/card_facts.h"
#include "os/cpu_ticks.h"
#include "os/disk_space.h"
#include "os/host_types.h"
#include "os/mem_info.h"
#include "os/mount_row.h"
#include "proto/types.h"
#include "svc/vfs.h"

namespace mister::fw {

void HostVitalsProbe::serve(os::RawMonotonicClock::time_point now) noexcept {
    const app::StatusDemand wanted = server_.demand();
    if (!wanted.wants_vitals()) {
        ticks_ = {};
        sampled_at_.reset();
        return;
    }
    if (sampled_at_.has_value() && now - *sampled_at_ < kPeriod)
        return;
    sampled_at_ = now;
    server_.publish(sample(wanted));
}

app::HostVitals HostVitalsProbe::sample(app::StatusDemand wanted) noexcept {
    app::HostVitals v{};
    if (const Ex<os::Uptime> up = os::read_uptime(paths_))
        v.uptime = *up;
    if (const Ex<os::MemInfo> mem = os::read_meminfo(paths_)) {
        v.memory = app::SpaceUse{
            .total = proto::FileSize::of(mem->total),
            .free = proto::FileSize::of(mem->available)
        };
    }
    sample_cpu_load_(v);
    v.cpu_speed = os::read_cpu_khz(paths_);
    sample_mounts_(v);
    v.usb_drive_mounted = svc::first_usb_drive(paths_.media).has_value();
    if (const std::optional<os::CardFacts> card = os::read_card(paths_)) {
        v.card = app::VitalsCard{
            .size = proto::FileSize::of(card->size),
            .name = card->name,
            .maker = card->maker
        };
    }
    v.time = os::read_time_facts(paths_);
    if (wanted.wants_battery())
        v.battery = battery_.sample();
    return v;
}

void HostVitalsProbe::sample_cpu_load_(app::HostVitals& out) noexcept {
    std::array<os::CpuTicks, app::HostVitals::kCpus> cpu_now{};
    const Ex<std::span<os::CpuTicks>> read = os::read_cpu_ticks(paths_, cpu_now);
    const std::size_t cpus = read ? read->size() : 0;
    for (std::size_t cpu = 0; cpu < app::HostVitals::kCpus; ++cpu) {
        if (cpu >= cpus) {
            ticks_[cpu].reset();
            continue;
        }
        const os::CpuTicks now = cpu_now[cpu];
        if (ticks_[cpu].has_value()) {
            const os::CpuTicks spent = now.since(*ticks_[cpu]);
            if (spent.counted())
                out.cpu_load[cpu] = spent.load();
        }
        ticks_[cpu] = now;
    }
}

void HostVitalsProbe::sample_mounts_(app::HostVitals& out) noexcept {
    const Ex<std::span<os::MountRow>> read = os::read_mounts(paths_, rows_);
    if (!read)
        return;
    std::size_t listed = 0;
    std::optional<std::size_t> games{};
    std::size_t games_point = 0;
    for (const os::MountRow& row : *read) {
        if (listed == app::HostVitals::kMounts)
            break;
        const std::string_view point = row.mount_point.view();
        const bool whole_point = !row.mount_point.clipped();
        app::VitalsMount mount{.row = row};
        if (row.kind == os::MountKind::LocalBlock && whole_point) {
            if (const Ex<os::DiskSpace> space = os::local_space(point)) {
                mount.space = app::SpaceUse{
                    .total = proto::FileSize::of(space->total),
                    .free = proto::FileSize::of(space->free)
                };
            }
        }

        if (whole_point
            && row.holds(games_root_)
            && (!games.has_value() || point.size() >= games_point)) {
            games = listed;
            games_point = point.size();
        }
        out.mounts[listed++] = mount;
    }
    if (games.has_value())
        out.mounts[*games]->holds_games = true;
}

}

namespace mister::infra::xthread {

template class DemandServer<app::StatusDemand, seat_owner::Ui, app::HostVitals, seat_owner::Diag>;

}
