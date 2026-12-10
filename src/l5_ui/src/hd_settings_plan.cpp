// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_settings_plan.h"

#include <string>

#include "infra/tally.h"
#include "ui/connect_port.h"
#include "ui/first_boot_notice.h"
#include "ui/free_space.h"
#include "ui/hd_plan_inputs.h"
#include "ui/hd_rows/hd_push_row.h"
#include "ui/page_context.h"
#include "ui/settings/setting_layout.h"
#include "ui/settings/settings_plan.h"

namespace mister::ui {

HdSettingsPlan::HdSettingsPlan(const HdPlanInputs& in)
    : ctx_(in.ctx),
      access_(in.ctx.settings, in.ctx.clock, in.ctx.launches.confirm) {
    TASTY_SEAT_BODY(HdSettingsPlan);
    owned_.reserve(app::hd::PageDescription::kMaxRows);
    keyed_.reserve(app::hd::PageDescription::kMaxRows);
    refs_.reserve(app::hd::PageDescription::kMaxRows);
    states_ = read_states_();
    build_();
}

void HdSettingsPlan::build_() {
    TASTY_SEAT_BODY(HdSettingsPlan);
    refs_.clear();
    keyed_.clear();
    owned_.clear();
    for (const SettingLayoutRow& r : kSettingLayout) {
        if (r.group != SettingGroup::Hub)
            continue;
        switch (r.kind) {
            case SettingLayoutRow::Kind::Group:
                owned_.push_back(std::make_unique<SettingGroupRow>(r.sub, state_of_(r.sub)));
                break;
            case SettingLayoutRow::Kind::Page:
                owned_.push_back(
                    std::make_unique<HdPushRow>(
                        HdPushRow::Spec{.label = r.label, .page = r.page, .icon = r.icon}
                    )
                );
                break;
            case SettingLayoutRow::Kind::Separator:
                owned_.push_back(std::make_unique<HdSeparatorRow>());
                break;
            case SettingLayoutRow::Kind::Key:
            case SettingLayoutRow::Kind::Verb:
            case SettingLayoutRow::Kind::Status:
            case SettingLayoutRow::Kind::View:
            case SettingLayoutRow::Kind::Header:
                break;
        }
    }
    keyed_.reserve(owned_.size());
    for (const std::unique_ptr<IRow>& row : owned_)
        refs_.emplace_back(keyed_.emplace_back(ctx_, *row));
}

std::string_view HdSettingsPlan::state_of_(SettingGroup group) const {
    TASTY_SEAT_BODY(HdSettingsPlan);
    if (group == SettingGroup::Picture)
        return states_.picture.view();
    if (group == SettingGroup::Network)
        return states_.network.view();
    if (group == SettingGroup::Storage)
        return states_.storage.view();
    if (group == SettingGroup::Changed)
        return states_.changed.view();
    return {};
}

HdSettingsPlan::States HdSettingsPlan::read_states_() const {
    TASTY_SEAT_BODY(HdSettingsPlan);
    States out{};
    if (access_.present()) {
        const svc::SettingId mode = svc::SettingId::VideoMode;
        (void)out.picture.assign(setting_value_label(mode, access_.current(mode)).view());
        const std::size_t differing = settings_differing(access_).size();
        if (differing != 0)
            (void)out.changed.assign(std::to_string(differing));
    }

    if (ctx_.connect && ctx_.connect->views().net) {
        const svc::connect::NetSummary& net = ctx_.connect->views().net->summary;
        if (net.lan_address) {
            (void)out.network.assign(net.lan_address->text().view());
        } else {
            (void)out.network.assign("Not connected");
        }
    }
    if (const std::optional<proto::FileSize> free = games_free_space(ctx_)) {
        const std::string amount = format_free_space(*free, FreeSpaceStyle::Hd);
        (void)out.storage.assign(amount);
        (void)out.storage.append(" free");
    }
    return out;
}

void HdSettingsPlan::refresh(const SystemFacts&, const SessionFacts&) {
    TASTY_SEAT_BODY(HdSettingsPlan);
    const States next = read_states_();
    if (next == states_)
        return;
    states_ = next;
    build_();
}

app::StatusDemand HdSettingsPlan::status_demand() const {
    TASTY_SEAT_BODY(HdSettingsPlan);
    return app::StatusDemand::vitals();
}

PageId HdSettingsPlan::id() const {
    TASTY_SEAT_BODY(HdSettingsPlan);
    return PageId::HdSettings;
}

PageFacts HdSettingsPlan::facts() const {
    TASTY_SEAT_BODY(HdSettingsPlan);
    PageFacts f{};
    f.allows_cfg_switch = true;
    return f;
}

std::string_view HdSettingsPlan::title() const {
    TASTY_SEAT_BODY(HdSettingsPlan);
    return "Settings";
}

std::span<const std::reference_wrapper<IRow>> HdSettingsPlan::rows() const {
    TASTY_SEAT_BODY(HdSettingsPlan);
    return refs_;
}

Footnote HdSettingsPlan::footnote(const IRow&) const {
    TASTY_SEAT_BODY(HdSettingsPlan);
    Footnote note{};
    if (FirstBootNotice::pending_in(ctx_))
        (void)note.banner.assign(FirstBootNotice::kText);
    return note;
}

void HdSettingsPlan::on_focus_moved() {
    TASTY_SEAT_BODY(HdSettingsPlan);
    FirstBootNotice::dismiss_in(ctx_);
}

bool HdSettingsPlan::rail() const noexcept {
    TASTY_SEAT_BODY(HdSettingsPlan);
    return true;
}

infra::Tally HdSettingsPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdSettingsPlan);
    return refusals_.sum(access_.refusals());
}

}
