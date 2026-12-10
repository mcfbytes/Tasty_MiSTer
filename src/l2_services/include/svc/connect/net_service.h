// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <chrono>
#include <cstddef>
#include <optional>
#include <span>
#include <utility>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/connect/host_name.h"
#include "os/connect/ipv4_addr.h"
#include "os/connect/net_detail.h"
#include "os/connect/net_if_facts.h"
#include "os/raw_monotonic_clock.h"
#include "svc/connect/connect_fd_delta.h"
#include "svc/connect/connect_request.h"
#include "svc/connect/net_probe.h"
#include "svc/connect/net_view.h"
#include "svc/connect/view_gen.h"

namespace mister::svc::connect {

template <class Probe = NetProbe>
class BasicNetService {
    TASTY_SEAT_RESIDENT(Connect);

public:
    static constexpr std::chrono::seconds kSummaryPeriod{3};
    static constexpr std::chrono::seconds kDetailPeriod{2};

    explicit BasicNetService(Probe probe = Probe{}) noexcept : probe_(std::move(probe)) {}

    void on(const ConnectRequest::NetPage& request) noexcept;

    [[nodiscard]] ConnectFdDelta tick(os::RawMonotonicClock::time_point now) noexcept;

    void fds_removed() noexcept {}

    [[nodiscard]] const NetView& view() const noexcept { return view_; }

    [[nodiscard]] bool engaged() const noexcept { return page_open_; }

private:
    using Interfaces = std::array<os::connect::NetIfFacts, NetView::kInterfaces>;

    void fill_detail_(
        NetView& next,
        const Ex<std::span<const os::connect::NetIfFacts>>& listed
    ) noexcept;

    void commit_(const NetView& next) noexcept;

    Probe probe_;
    NetView view_{};
    bool page_open_ = false;
    bool summarised_ = false;
    os::RawMonotonicClock::time_point summarised_at_{};
    os::RawMonotonicClock::time_point detailed_at_{};
};

template <class Probe>
void BasicNetService<Probe>::on(const ConnectRequest::NetPage& request) noexcept {
    if (request.open == page_open_)
        return;
    page_open_ = request.open;
    if (page_open_)
        return;
    NetView next = view_;
    next.detail = false;
    next.host_name.reset();
    next.interfaces = {};
    next.resolvers = {};
    commit_(next);
}

template <class Probe>
ConnectFdDelta BasicNetService<Probe>::tick(os::RawMonotonicClock::time_point now) noexcept {
    const bool summary_due = !summarised_ || now - summarised_at_ >= kSummaryPeriod;
    const bool detail_due = page_open_ && (!view_.detail || now - detailed_at_ >= kDetailPeriod);
    if (!summary_due && !detail_due)
        return ConnectFdDelta{};
    Interfaces ifs{};
    const Ex<std::span<const os::connect::NetIfFacts>> listed = probe_.interfaces(ifs);
    NetView next = view_;
    summarised_ = true;
    summarised_at_ = now;

    if (listed)
        next.summary = NetSummary::of(*listed);
    if (detail_due) {
        detailed_at_ = now;
        fill_detail_(next, listed);
    }
    commit_(next);
    return ConnectFdDelta{};
}

template <class Probe>
void BasicNetService<Probe>::fill_detail_(
    NetView& next,
    const Ex<std::span<const os::connect::NetIfFacts>>& listed
) noexcept {
    next.detail = true;
    if (const Ex<os::connect::HostName> name = probe_.host_name())
        next.host_name = *name;
    else
        next.host_name.reset();
    if (listed) {
        for (std::size_t i = 0; i < next.interfaces.size(); ++i) {
            if (i < listed->size())
                next.interfaces[i] = (*listed)[i];
            else
                next.interfaces[i].reset();
        }
    }
    std::array<os::connect::Ipv4Addr, NetView::kResolvers> dns{};
    const std::span<const os::connect::Ipv4Addr> resolvers = probe_.resolvers(dns);
    for (std::size_t i = 0; i < next.resolvers.size(); ++i) {
        if (i < resolvers.size())
            next.resolvers[i] = resolvers[i];
        else
            next.resolvers[i].reset();
    }
}

template <class Probe>
void BasicNetService<Probe>::commit_(const NetView& next) noexcept {
    if (next.same_facts(view_))
        return;
    const ViewGen gen = view_.gen.next();
    view_ = next;
    view_.gen = gen;
}

using NetService = BasicNetService<NetProbe>;

}
