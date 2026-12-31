// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_about_plan.h"

#include <array>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "ui/free_space.h"
#include "ui/hd_plan_inputs.h"
#include "ui/hd_rows/hd_header_row.h"
#include "ui/page_context.h"
#include "ui/page_launches.h"
#include "ui/reader_launch.h"
#include "ui/reader_request.h"
#include "ui/settings/settings_plan.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;

constexpr std::string_view kVersionLabel = "Firmware";
constexpr std::string_view kLinuxLabel = "Linux image";
constexpr std::string_view kKernelLabel = "Kernel";
constexpr std::string_view kRealTimeLabel = "Real-time kernel";
constexpr std::string_view kStorageLabel = "Storage";
constexpr std::string_view kSoftwareLabel = "Software";
constexpr std::string_view kLicencesLabel = "Licences & credits";
constexpr std::string_view kUnknown = "Unknown";
constexpr std::string_view kSoftwareHelp = "Opens Scripts, where the update scripts are.";
constexpr std::string_view kLicenceHelp = "Opens the licences and credits in full.";

constexpr std::array<HdAboutState::Credit, 2> kCredits{{
    {.label = "Firmware", .value = "GPL v3"},
    {.label = "Icon set", .value = "In-house, Lucide (ISC)"},
}};

constexpr std::string_view kLicenceText =
    "# Licences and credits\n"
    "\n"
    "## This firmware\n"
    "\n"
    "The firmware is free software under the GNU General Public License, version 3. You may share "
    "and change it under that licence. Its full text is the LICENSE file of the source code.\n"
    "\n"
    "## Icons\n"
    "\n"
    "Some icons are drawn for this firmware. The rest come from Lucide, under the ISC licence; "
    "the parts of Lucide that come from Feather are under the MIT licence.\n"
    "\n"
    "## Fonts\n"
    "\n"
    "- Noto Sans, under the SIL Open Font License 1.1.\n"
    "- Pixel Operator 8, under CC0 1.0.\n"
    "\n"
    "## Menu toolkit\n"
    "\n"
    "The HD menu is drawn with Slint, used under the GNU General Public License, version 3.\n"
    "\n"
    "## Libraries\n"
    "\n"
    "- libchdr, which reads CHD disc images: BSD 3-Clause licence.\n"
    "- minizip, which reads ZIP archives: zlib licence.\n"
    "- zlib, compression: zlib licence.\n"
    "- LZO, the recorder's video mode where it is built in: GNU General Public License, "
    "version 2 or later.\n"
    "\n"
    "Each licence's full text ships with that project's source code.\n";

std::string_view real_time_word(KernelRt kernel) noexcept {
    switch (kernel) {
        case KernelRt::PreemptRt:
            return "PREEMPT_RT";
        case KernelRt::NotRt:
            return "Not RT";
        case KernelRt::Unknown:
            break;
    }
    return kUnknown;
}

}

auto HdAboutPlan::about_of(const SystemFacts& facts, const PageView& at) const -> AboutFacts {
    TASTY_SEAT_BODY(HdAboutPlan);

    std::string storage = facts.storage_usb ? "USB"
                                            : (facts.storage_sd_fallback ? "SD (fallback)" : "SD");
    if (const std::optional<proto::FileSize> free = games_free_space(at.ctx)) {
        storage += ", ";
        storage += format_free_space(*free, FreeSpaceStyle::Hd);
    }
    const std::string_view release = facts.kernel_release.view();
    return AboutFacts{
        .version = std::string{facts.version.view()},
        .os_version = std::string{facts.os_version.view()},
        .kernel = std::string{release.empty() ? kUnknown : release},
        .real_time = std::string{real_time_word(facts.kernel)},
        .storage = std::move(storage)
    };
}

HdAboutState::HdAboutState(const SessionFacts& session)
    : scripts_entry_(session),
      offers_scripts_(session.offers_scripts()) {
    TASTY_SEAT_BODY(HdAboutState);
}

HdAboutPlan::HdAboutPlan(const HdPlanInputs& in) : HdRowPlan<HdAboutState>(in.at.ctx.session) {
    TASTY_SEAT_BODY(HdAboutPlan);
    state_.shown_ = about_of(in.at.ctx.sys, in.at.view());
    build_();
}

void HdAboutPlan::build_() {
    TASTY_SEAT_BODY(HdAboutPlan);
    const auto value_row = [this](std::string_view label, std::string_view text) {
        HdValueRow::Value v{};
        (void)v.assign(text);
        list_.add(std::make_unique<HdValueRow>(HdValueRow::Spec{.label = label, .value = v}));
    };
    value_row(kVersionLabel, state_.shown_.version);
    value_row(kLinuxLabel, state_.shown_.os_version);
    value_row(kKernelLabel, state_.shown_.kernel);
    value_row(kRealTimeLabel, state_.shown_.real_time);
    value_row(kStorageLabel, state_.shown_.storage);
    if (state_.offers_scripts_)
        list_.add(std::make_unique<HdAboutState::SoftwareRow>()).help = kSoftwareHelp;
    list_.add(std::make_unique<HdHeaderRow>(kLicencesLabel));
    for (const HdAboutState::Credit& credit : kCredits)
        list_.add(std::make_unique<HdAboutState::LicenceRow>(credit)).help = kLicenceHelp;
}

PageId HdAboutPlan::id() const {
    TASTY_SEAT_BODY(HdAboutPlan);
    return PageId::HdAbout;
}

std::string_view HdAboutPlan::title() const {
    TASTY_SEAT_BODY(HdAboutPlan);
    return "About";
}

void HdAboutPlan::refresh(PageCall& at) {
    TASTY_SEAT_BODY(HdAboutPlan);
    state_.scripts_entry_.on_facts(at.ctx.session);
    AboutFacts next = about_of(at.ctx.sys, at.view());
    if (next == state_.shown_)
        return;
    state_.shown_ = std::move(next);
    list_.clear();
    build_();
}

infra::Tally HdAboutPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdAboutPlan);
    return state_.refusals_.sum(state_.scripts_entry_.refusals());
}

Transition HdAboutState::open_licences_(PageCall& at) {
    TASTY_SEAT_BODY(HdAboutState);
    if (!at.ctx.launches.reader) {
        refusals_.add();
        return Transition{};
    }
    return at.ctx.launches.reader->open(
        PageId::HdReader,
        ReaderRequest::built_in(kLicenceText, std::string{kLicencesLabel})
    );
}

app::StatusDemand HdAboutPlan::status_demand() const {
    TASTY_SEAT_BODY(HdAboutPlan);
    return app::StatusDemand::vitals();
}

Row HdAboutState::LicenceRow::describe(const HdAboutState&, const RowView&) const {
    TASTY_SEAT_BODY(LicenceRow);
    Row r{};
    r.kind = RowKind::Value;
    (void)r.label.assign(credit_.label);
    (void)r.value.assign(credit_.value);
    return r;
}

Transition HdAboutState::LicenceRow::select(HdAboutState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(LicenceRow);
    return s.open_licences_(cx.at);
}

Row HdAboutState::SoftwareRow::describe(const HdAboutState&, const RowView&) const {
    TASTY_SEAT_BODY(SoftwareRow);
    Row r{};
    r.kind = RowKind::Submenu;
    (void)r.label.assign(kSoftwareLabel);
    return r;
}

Transition HdAboutState::SoftwareRow::select(HdAboutState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(SoftwareRow);
    return s.scripts_entry_.open(cx.at);
}

std::optional<Transition> HdAboutPlan::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(HdAboutPlan);
    return state_.scripts_entry_.answer(answer, at);
}

}
