// SPDX-License-Identifier: GPL-3.0-or-later
#include "connect_block.h"

#include <string>
#include <utility>

#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "open_verdict.h"
#include "os/connect/net_detail.h"
#include "os/connect/wpa_ctrl.h"
#include "svc/connect/bt_service.h"
#include "svc/connect/ifup_starter.h"
#include "svc/connect/net_service.h"
#include "svc/connect/wpa_conf_store.h"

namespace mister::fw {

ConnectBlock::ConnectBlock(
    const ConnectPaths& paths,
    ConnectBlockWires& wires,
    xthread::WakeRef<SeatTag::Connect> connect_wake,
    SeatStops& stops,
    const app::input::BtIdleCell& bt_idle,
    OpenVerdict& verdict
) noexcept
    : wires_(wires),
      bt_idle_(bt_idle),
      port_{wires_.channel_.sender(), wires_.channel_.viewer()},
      paths_(paths) {
    if (auto set = os::EpollSet::create(); !set) {
        verdict.refuse("T-CONNECT: EpollSet::create", set.error());
    } else if (auto fds = stops.open(connect_wake); !fds) {
        verdict.refuse("T-CONNECT: ParkFds::create", fds.error());
    } else {
        epoll_.emplace(std::move(*set));
        fds_.emplace(std::move(*fds));
    }
}

void ConnectBlock::latch(const os::IClock& clock) noexcept {
    app::connect::ConnectChannel::Server server = wires_.channel_.server();
    if (!server)
        fatal(Error{Errc::busy, ERR_SITE(), 0}, "connect server minted twice");
    const os::connect::NetProbePaths net_paths{
        .net_class = paths_.net_class,
        .route = paths_.net_route,
        .resolv = paths_.resolv,
        .lease_dir = paths_.lease_dir
    };
    host_.emplace(
        std::move(seated(epoll_, "T-CONNECT bound past a refused open")),
        app::connect::WifiService{
            os::connect::WpaCtrlOpener{},
            svc::connect::WpaConfStore{std::string{paths_.conf}},
            svc::connect::IfupStarter{},
            std::string{paths_.net_class}
        },
        app::connect::BtService{std::string{paths_.bus_socket}},
        app::connect::ConnectHost::Wiring{
            .server = std::move(server),
            .clock = clock,
            .bt_idle = infra::OptRef<const app::input::BtIdleCell>{bt_idle_}
        },
        app::connect::NetService{svc::connect::NetProbe{.paths = net_paths}}
    );
}

std::optional<app::connect::ConnectMain> ConnectBlock::make_main(const MainCx&) noexcept {
    if (!host_ || !fds_)
        return std::nullopt;
    return std::optional<app::connect::ConnectMain>{
        std::in_place,
        *host_,
        std::move(seated(fds_, "T-CONNECT bound past a refused open"))
    };
}

}
