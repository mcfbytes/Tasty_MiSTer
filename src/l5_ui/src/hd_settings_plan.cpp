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

HdSettingsState::HdSettingsState(const HdPlanInputs&) {
    TASTY_SEAT_BODY(HdSettingsState);
}

HdSettingsPlan::HdSettingsPlan(const HdPlanInputs& in) : HdRowPlan<HdSettingsState>(in) {
    TASTY_SEAT_BODY(HdSettingsPlan);
    state_.states_ = read_states_(in.at.view());
    build_();
}

void HdSettingsPlan::build_() {
    TASTY_SEAT_BODY(HdSettingsPlan);
    list_.clear();
    for (const SettingLayoutRow& r : kSettingLayout) {
        if (r.group != SettingGroup::Hub)
            continue;
        switch (r.kind) {
            case SettingLayoutRow::Kind::Group:
                list_.add(std::make_unique<SettingGroupRow>(r.sub, state_of_(r.sub))).notice = true;
                break;
            case SettingLayoutRow::Kind::Page:
                list_
                    .add(
                        std::make_unique<HdPushRow>(
                            HdPushRow::Spec{.label = r.label, .page = r.page, .icon = r.icon}
                        )
                    )
                    .notice = true;
                break;
            case SettingLayoutRow::Kind::Separator:
                list_.add(std::make_unique<HdSeparatorRow>()).notice = true;
                break;
            case SettingLayoutRow::Kind::Key:
            case SettingLayoutRow::Kind::Verb:
            case SettingLayoutRow::Kind::Status:
            case SettingLayoutRow::Kind::View:
            case SettingLayoutRow::Kind::Header:
                break;
        }
    }
}

std::string_view HdSettingsPlan::state_of_(SettingGroup group) const {
    TASTY_SEAT_BODY(HdSettingsPlan);
    if (group == SettingGroup::Picture)
        return state_.states_.picture.view();
    if (group == SettingGroup::Network)
        return state_.states_.network.view();
    if (group == SettingGroup::Storage)
        return state_.states_.storage.view();
    if (group == SettingGroup::Changed)
        return state_.states_.changed.view();
    return {};
}

HdSettingsPlan::States HdSettingsPlan::read_states_(const PageView& at) const {
    TASTY_SEAT_BODY(HdSettingsPlan);
    States out{};
    if (state_.access_.present(at)) {
        const svc::SettingId mode = svc::SettingId::VideoMode;
        (void)out.picture.assign(
            setting_value_label(mode, state_.access_.current(mode, at)).view()
        );
        const std::size_t differing = settings_differing(state_.access_, at).size();
        if (differing != 0)
            (void)out.changed.assign(std::to_string(differing));
    }

    if (at.ctx.connect.views().net) {
        const svc::connect::NetSummary& net = at.ctx.connect.views().net->summary;
        if (net.lan_address) {
            (void)out.network.assign(net.lan_address->text().view());
        } else {
            (void)out.network.assign("Not connected");
        }
    }
    if (const std::optional<proto::FileSize> free = games_free_space(at.ctx)) {
        const std::string amount = format_free_space(*free, FreeSpaceStyle::Hd);
        (void)out.storage.assign(amount);
        (void)out.storage.append(" free");
    }
    return out;
}

void HdSettingsPlan::refresh(PageCall& at) {
    TASTY_SEAT_BODY(HdSettingsPlan);
    const States next = read_states_(at.view());
    if (next == state_.states_)
        return;
    state_.states_ = next;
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

Footnote HdSettingsPlan::row_footnote(RowIndex, const PageView& at) const {
    TASTY_SEAT_BODY(HdSettingsPlan);
    Footnote note{};
    if (FirstBootNotice::pending_in(at.ctx))
        (void)note.banner.assign(FirstBootNotice::kText);
    return note;
}

void HdSettingsPlan::on_focus_moved(PageCall& at) {
    TASTY_SEAT_BODY(HdSettingsPlan);
    FirstBootNotice::dismiss_in(at.ctx);
}

bool HdSettingsPlan::rail() const noexcept {
    TASTY_SEAT_BODY(HdSettingsPlan);
    return true;
}

infra::Tally HdSettingsPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdSettingsPlan);
    return state_.refusals_.sum(state_.access_.refusals());
}

std::optional<Transition> HdSettingsPlan::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(HdSettingsPlan);
    return state_.access_.answer(answer, at);
}

}
