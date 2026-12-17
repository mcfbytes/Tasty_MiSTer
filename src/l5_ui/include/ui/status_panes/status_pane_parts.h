// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "app/hd/icon_id.h"
#include "app/hd/page_description.h"
#include "app/host_vitals.h"
#include "app/status_demand.h"
#include "infra/index_set.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "ui/connect_demand.h"
#include "ui/footnote.h"
#include "ui/privacy_mask.h"
#include "ui/status_pane.h"
#include "ui/types.h"

namespace mister::ui {

struct HdPlanInputs;
struct PageContext;

class StatusPaneParts final {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Line {
        app::hd::PageDescription::RowKind kind = app::hd::PageDescription::RowKind::Value;
        std::string label{};
        std::string value{};
        app::hd::IconId value_icon = app::hd::IconId::None;
        std::optional<PrivateKind> private_kind{};
    };

    struct Brief {
        std::string_view title{};
        app::StatusDemand status{};
        ConnectDemand connect{};
    };

    StatusPaneParts(const HdPlanInputs& in, Brief brief);
    StatusPaneParts(const StatusPaneParts&) = delete;
    StatusPaneParts& operator=(const StatusPaneParts&) = delete;

    [[nodiscard]] const PageContext& ctx() const noexcept {
        TASTY_SEAT_BODY(StatusPaneParts);
        return ctx_;
    }

    [[nodiscard]] infra::OptRef<const app::HostVitals> vitals() const;
    [[nodiscard]] bool port_wired() const;

    [[nodiscard]] std::string unanswered(bool may_arrive) const;

    [[nodiscard]] const Brief& brief() const noexcept { return brief_; }

    [[nodiscard]] app::hd::PageDescription::Row describe(const Line& line, RowIndex at) const;

    void toggle_reveal(const Line& line, RowIndex at);

    [[nodiscard]] Footnote footnote(const Line& line, RowIndex at) const;

private:
    using Revealed = infra::IndexSet<RowIndex, MenuMask::kBits>;

    const PageContext& ctx_;
    Brief brief_;
    StatusWait wait_;
    Revealed revealed_{};
};

}
