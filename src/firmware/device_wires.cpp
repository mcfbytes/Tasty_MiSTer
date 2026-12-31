// SPDX-License-Identifier: GPL-3.0-or-later
#include "device_wires.h"

#include <utility>

namespace mister::fw {

DeviceWires::DeviceWires(const BootParts& plat, Ground& g) noexcept
    : io_doorbells_(open_io_doorbells_(g.verdict)),
      main_doorbells_(open_main_doorbells_(g.verdict)),
      rt_disk_kick_(plat.rt_wake.kicker()),
      disk_relays_{g.wakes.io_wake, g.clock, infra::OptRef<app::DiskRelay::RtKick>{rt_disk_kick_}},
      input_rx_{g.wakes.input_wake},
      switch_park_{g.wakes.main_wake},
      main_rx_{g.wakes.main_wake},
      owner_cells_{g.wakes.main_wake},
      menu_keys_{g.wakes.ui_wake},
      uart_handoffs_{g.wakes.ui_wake},
      ui_writes_{plat.vfs, g.wakes.io_wake},
      doc_reads_{plat.vfs, g.wakes.io_wake},
      window_map_{plat.aperture_node},
      io_window_map_{plat.aperture_node},
      ui_window_map_{plat.aperture_node} {}

std::optional<os::EpollSet> DeviceWires::open_io_doorbells_(OpenVerdict& verdict) noexcept {
    auto s = os::EpollSet::create();
    if (!s) {
        verdict.refuse("T-IO: epoll_create1(doorbells)", s.error());
        return std::nullopt;
    }
    return std::optional<os::EpollSet>{std::move(*s)};
}

std::optional<os::EpollSet> DeviceWires::open_main_doorbells_(OpenVerdict& verdict) noexcept {
    auto s = os::EpollSet::create();
    if (!s) {
        verdict.refuse("MAIN: epoll_create1(doorbells)", s.error());
        return std::nullopt;
    }
    return std::optional<os::EpollSet>{std::move(*s)};
}

}
