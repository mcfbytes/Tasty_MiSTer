// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "svc/connect/net_view.h"
#include "ui/status_panes/pane_unit.h"
#include "ui/status_panes/status_pane_of.h"
#include "ui/status_panes/status_pane_parts.h"

namespace mister::ui {

struct HdPlanInputs;

enum class NetItem : std::uint8_t {
    Name,
    None,
    Header,
    Link,
    Address,
    Ipv6,
    Ipv6More,
    Mac,
    Gateway,
    From,
    Lease,
    Dns,
};

class NetworkStatusPane final : public StatusPaneOf<NetItem> {
    TASTY_SEAT_RESIDENT(Ui);

public:
    explicit NetworkStatusPane(const HdPlanInputs& in);

private:
    [[nodiscard]] static Layout layout_();
    [[nodiscard]] infra::OptRef<const svc::connect::NetView> net_(const PageView& at) const;
    [[nodiscard]] bool do_shown(
        const StatusPaneParts& parts,
        NetItem item,
        PaneUnit unit,
        const PageView& at
    ) const override;
    [[nodiscard]] Line do_line(
        const StatusPaneParts& parts,
        NetItem item,
        PaneUnit unit,
        const PageView& at
    ) const override;
};

}
