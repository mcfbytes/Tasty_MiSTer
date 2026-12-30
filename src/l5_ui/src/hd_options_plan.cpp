// SPDX-License-Identifier: GPL-3.0-or-later
#include "infra/opt_ref.h"
#include "ui/hd_options_plan.h"

#include <algorithm>
#include <array>
#include <memory>
#include <string>
#include <utility>

#include "app/cmd_verb.h"
#include "app/cmd_verb_sink.h"
#include "app/config_slot_cell.h"
#include "app/core_scope.h"
#include "app/ui_request.h"
#include "infra/message_sum.h"
#include "proto/standard_item.h"
#include "svc/types.h"
#include "ui/config_slots_mode.h"
#include "ui/confirm_launch.h"
#include "ui/confirm_page.h"
#include "ui/core_port.h"
#include "ui/hd_label.h"
#include "ui/hd_rows/hd_separator_row.h"
#include "ui/option_host.h"
#include "ui/options_lend.h"
#include "ui/options_model.h"
#include "ui/option_item.h"
#include "ui/option_help.h"
#include "ui/options_surface.h"
#include "ui/page_arg.h"
#include "ui/page_ask.h"
#include "ui/missing_tool.h"
#include "ui/page_context.h"
#include "ui/placement.h"
#include "ui/reader_launch.h"
#include "ui/reader_request.h"
#include "ui/settings/setting_group.h"
#include "ui/settings/setting_query.h"
#include "ui/settings/status_setting_rows.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;

constexpr std::string_view kStandardHeading = "Standard options";
constexpr std::string_view kOptionsHeadingTail = " options - press Save settings to keep";
constexpr std::string_view kUnnamedCore = "Core";
constexpr std::string_view kVolumeTail = " volume";
constexpr std::array<std::string_view, 2> kResetBody{
    "Reset this core's settings",
    "to their defaults?"
};
constexpr std::array<std::string_view, 1> kAckBody{"Sent to the core."};
constexpr std::array<std::string_view, 1> kAckChoices{"OK"};

constexpr std::array<proto::StandardItem, 3> kQuickItems{
    proto::StandardItem::AspectRatio,
    proto::StandardItem::Scandoubler,
    proto::StandardItem::PauseOnOsd,
};

constexpr RowKey plan_key(OptionsPlanRow row) noexcept {
    return RowKey::in_space(RowKeySpace::Save, RowKey::Ordinal::of_enum(row));
}

static_assert(plan_key(OptionsPlanRow::Save) == RowKey::save(), "Save keeps the row it had");

class SelectProbe final : public IOptionHost {
public:
    void refuse() override { refused = true; }

    proto::FieldValue field(proto::BitField, const PageView&) const override { return {}; }

    void write_status(proto::BitField, proto::FieldValue, PageCall&) override {}

    void toggle(proto::BitField, bool, PageCall&) override {}

    Transition open_browser(const OptionItem&, PageCall&) override { return Transition{}; }

    PageId core_page(CorePage which) const override {
        asked = which;
        return PageId::None;
    }

    Transition open_manual(std::string_view rel, PageCall&) override {
        refused = refused || rel.empty();
        return Transition{};
    }

    bool refused = false;
    mutable std::optional<CorePage> asked{};
};

HdRowList<HdOptionsState>::Label label_of(std::string_view text) {
    HdRowList<HdOptionsState>::Label out{};
    (void)out.assign(text);
    return out;
}

bool blank(std::string_view s) noexcept {
    return s.find_first_not_of(' ') == s.npos;
}

}

HdOptionsState::HdOptionsState(const HdOptionsSession& session, const PageCall& at)
    : title_(at.options ? std::string{at.options->desk.heading()} : std::string{}),
      conf_gen_(session.conf_gen),
      entered_(session.entered),
      core_(session.core),
      reset_(
          HdAskRow::Spec{
              .label = "Reset to defaults",
              .body = kResetBody,
              .offered = session.entered && at.ctx.launches.confirm.has_value(),
              .key = plan_key(OptionsPlanRow::Reset)
          }
      ) {
    TASTY_SEAT_BODY(HdOptionsState);
    if (session.table)
        standard_ = standard_bits_of(*session.table);
}

HdOptionsPlan::HdOptionsPlan(
    const HdOptionsSpec& spec,
    const HdOptionsSession& session,
    PageCall& at
)
    : HdRowPlan<HdOptionsState>(session, at) {
    TASTY_SEAT_BODY(HdOptionsPlan);
    if (!at.options)
        return;
    const OptionsModel& model = at.options->desk.model();
    Build build{.model = model, .placer = Placer(model, spec.slots, at.menu.verbs, spec.facts, at)};
    const bool root = model.page() == proto::kRootSubmenu;
    if (root)
        quick_(build, at);
    options_(build, root, at);
    if (root)
        pushes_(build, spec, at);
    pinned_group_(root);
}

HdOptionsPlan::Probed HdOptionsPlan::probe_(const OptionItem& it, PageCall& at) {
    SelectProbe probe;
    const Transition t = it.select(probe, at);
    return Probed{.t = t, .refused = probe.refused, .asked = probe.asked};
}

bool HdOptionsPlan::acts_(const OptionItem& it, PageCall& at) {
    return !probe_(it, at).refused;
}

std::string HdOptionsState::core_name_() const {
    return core_.empty() ? std::string{kUnnamedCore} : core_;
}

void HdOptionsPlan::add_option_(RowIndex at_item, const OptionItem& it, PageCall& at) {
    TASTY_SEAT_BODY(HdOptionsPlan);
    const std::optional<RowKey> key = it.key();
    const auto made = [&]() -> std::unique_ptr<IStateRow<HdOptionsState>> {
        if (state_.entered_) {
            if (proto::FieldCount::saturating(it.values.size()).holds(kFirstSheetValue))
                return std::make_unique<HdOptionsState::SheetRow>(at_item, key);
            if (at.ctx.launches.confirm
                && !it.answers_later
                && probe_(it, at).t.kind() == Transition::Kind::CloseAll)
                return std::make_unique<HdOptionsState::AckRow>(at_item, key, hd_label(it.label));
        }
        return std::make_unique<HdOptionsState::ItemRow>(at_item, key);
    };
    HdRowList<HdOptionsState>::Entry& entry = list_.add(made());
    if (!state_.standard_)
        return;
    const std::optional<std::string_view> help = option_help_of(
        standard_item_of(*state_.standard_, it.bits)
    );
    if (help)
        entry.help = *help;
}

void HdOptionsPlan::quick_(Build& build, PageCall& at) {
    TASTY_SEAT_BODY(HdOptionsPlan);
    if (state_.standard_) {
        for (const proto::StandardItem standard : kQuickItems) {
            const std::optional<proto::BitField> bits = (*state_
                                                              .standard_)[infra::ordinal(standard)];
            if (!bits)
                continue;
            RowIndex i{};
            for (const std::unique_ptr<OptionItem>& owned : build.model.items()) {
                const OptionItem& it = *owned;
                const RowIndex here_at = i;
                i = i.next();
                if (it.values.empty() || it.bits != *bits)
                    continue;
                const bool here = it.drawn_row
                    && it.selectable_index
                    && host_of(build.placer.of(it)) == PageId::HdCoreSettings;
                if (here && acts_(it, at)) {
                    build.quick.push_back(&it);
                    add_option_(here_at, it, at);
                }
                break;
            }
        }
    }
    if (state_.entered_) {
        std::unique_ptr<IRow> volume = status_setting_row(StatusSetting::CoreVolume, at.ctx);
        if (volume) {
            HdRowList<HdOptionsState>::Entry& entry = list_.add(std::move(volume));
            entry.label = label_of(state_.core_name_() + std::string{kVolumeTail});
            entry.key = plan_key(OptionsPlanRow::CoreVolume);
        }
        if (at.ctx.route)
            list_.add(std::make_unique<HdOptionsState::ScreenshotRow>());
    }
    if (list_.size() != RowCount{})
        list_.insert(RowIndex{}, std::make_unique<HdHeaderRow>(kStandardHeading));
}

void HdOptionsPlan::options_(Build& build, bool root, PageCall& at) {
    TASTY_SEAT_BODY(HdOptionsPlan);
    bool lead = root;
    bool gap = false;
    bool section_rows = false;
    std::string heading;
    RowIndex i{};
    for (const std::unique_ptr<OptionItem>& owned : build.model.items()) {
        const OptionItem& it = *owned;
        const RowIndex here = i;
        i = i.next();
        const Placement p = build.placer.of(it);
        state_.has_about_ = state_.has_about_ || host_of(p) == PageId::HdCoreAbout;
        if (!it.drawn_row || host_of(p) != PageId::HdCoreSettings)
            continue;

        if (!it.selectable_index) {
            gap = true;
            const std::string named = hd_label(it.label);
            if (!blank(named))
                heading = named;
            continue;
        }
        if (std::ranges::find(build.quick, &it) != build.quick.end())
            continue;
        const Probed probed = probe_(it, at);
        if (probed.refused)
            continue;

        if (root && probed.asked == CorePage::Dips) {
            build.dip = here;
            continue;
        }
        if (lead) {
            list_.add(
                std::make_unique<HdHeaderRow>(
                    state_.core_name_() + std::string{kOptionsHeadingTail}
                )
            );
            lead = false;
            section_rows = false;
        }
        if (!heading.empty()) {
            list_.add(std::make_unique<HdHeaderRow>(heading));
            section_rows = false;
        } else if (gap && section_rows) {
            list_.add(std::make_unique<HdSeparatorRow>());
        }
        heading.clear();
        gap = false;
        section_rows = true;
        add_option_(here, it, at);
    }
}

void HdOptionsPlan::pushes_(const Build& build, const HdOptionsSpec& spec, PageCall& at) {
    TASTY_SEAT_BODY(HdOptionsPlan);
    const auto push = [this](const HdPushRow::Spec& row) -> HdRowList<HdOptionsState>::Entry& {
        return list_.add(std::make_unique<HdPushRow>(row));
    };
    if (build.dip) {
        const OptionItem& dip = *RowSpan<const std::unique_ptr<OptionItem>>{
            build.model.items()
        }[*build.dip];
        HdRowList<HdOptionsState>::Entry& entry = list_.add(
            std::make_unique<HdOptionsState::ItemRow>(*build.dip, dip.key())
        );
        entry.label = label_of("DIP switches");
        entry.key = push_row_key(PageId::HdDips);
    }
    const bool entered = state_.entered_;
    if (spec.offers_overrides && entered && at.ctx.filters)
        push({.label = "Video processing", .page = PageId::HdVideoProc});
    if (entered && at.ctx.audio)
        push(
            {.label = "Sound",
             .page = PageId::HdSettingsGroup,
             .arg = PageArg{SettingQuery{
                 .arm = SettingQuery::ByGroup{.group = SettingGroup::Sound}
             }},
             .key = push_row_key(PageId::HdSettingsGroup, SettingGroup::Sound)}
        );
    if (entered && at.ctx.core.uart() && at.ctx.core.uart()->binding.capable()) {
        const bool tool = at.ctx.sys.tools.has(app::ImageTool::Uartmode);
        HdRowList<HdOptionsState>::Entry& serial = push(
            {.label = "Serial & MIDI", .page = PageId::Uart, .enabled = tool}
        );
        if (!tool)
            serial.help = missing_tool_help(app::ImageTool::Uartmode);
    }

    const auto& slots = at.menu.config_slots;
    if (slots.count != decltype(slots.count){}) {
        push(
            {.label = "Load configuration",
             .page = PageId::HdConfigSlots,
             .arg = PageArg{ConfigSlotsMode::Load},
             .key = push_row_key(PageId::HdConfigSlots, ConfigSlotsMode::Load)}
        );
        push(
            {.label = "Save configuration",
             .page = PageId::HdConfigSlots,
             .arg = PageArg{ConfigSlotsMode::Save},
             .key = push_row_key(PageId::HdConfigSlots, ConfigSlotsMode::Save)}
        );
    }

    if (entered && at.ctx.controllers) {
        push(
            {.label = {}, .page = PageId::HdDefineWizard, .arg = PageArg{svc::KeyHash{}}}
        ).label = label_of("Define " + state_.core_name_() + " buttons");
    }
    if (spec.offers_overrides)
        push(
            {.label = "Overrides for this core",
             .page = PageId::HdSettingsGroup,
             .arg = PageArg{SettingQuery{.arm = SettingQuery::CoreOverrides{}}}}
        );
}

void HdOptionsPlan::pinned_group_(bool root) {
    TASTY_SEAT_BODY(HdOptionsPlan);

    if (!root && list_.size() == RowCount{})
        return;
    if (list_.size() != RowCount{})
        list_.add(std::make_unique<HdSeparatorRow>());
    list_.add(std::make_unique<HdSaveRow>());
    state_.pinned_ = kOneRow;
    if (!root)
        return;
    if (state_.entered_) {
        list_.add(std::make_unique<HdOptionsState::ResetRow>());
        state_.pinned_ += kOneRow;
    }
    if (state_.has_about_) {
        list_.add(
            std::make_unique<HdPushRow>(
                HdPushRow::Spec{.label = "About this core", .page = PageId::HdCoreAbout}
            )
        );
        state_.pinned_ += kOneRow;
    }
}

Transition HdOptionsState::take_screenshot_(PageCall& at) {
    TASTY_SEAT_BODY(HdOptionsState);
    const bool sent = at.ctx.route && at.ctx.route->on(app::CmdVerb::Screenshot{});
    if (!sent) {
        refusals_.add();
        return Transition{};
    }
    return Transition::close_all();
}

AskId HdOptionsPlan::held_ask() const noexcept {
    TASTY_SEAT_BODY(HdOptionsPlan);
    return state_.reset_.asked();
}

void HdOptionsPlan::hold_ask(AskId ask) noexcept {
    TASTY_SEAT_BODY(HdOptionsPlan);
    state_.reset_.adopt(ask);
}

Transition HdOptionsState::reset_yes_(PageCall& at) {
    TASTY_SEAT_BODY(HdOptionsState);
    const app::UiRequest::ResetCoreDefaults ask{.scope = app::CoreScope{conf_gen_}};
    if (!push_ask(at.ctx.ui_requests, ask))
        refusals_.add();
    return Transition::pop();
}

PageId HdOptionsPlan::id() const {
    TASTY_SEAT_BODY(HdOptionsPlan);
    return PageId::HdCoreSettings;
}

std::string_view HdOptionsPlan::title() const {
    TASTY_SEAT_BODY(HdOptionsPlan);
    return state_.title_;
}

RowCount HdOptionsPlan::pinned() const noexcept {
    TASTY_SEAT_BODY(HdOptionsPlan);
    return state_.pinned_;
}

infra::Tally HdOptionsPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdOptionsPlan);
    return state_.refusals_;
}

std::optional<RowKey> HdOptionsState::ItemRow::key() const {
    TASTY_SEAT_BODY(ItemRow);
    return key_;
}

Row HdOptionsState::ItemRow::describe(const HdOptionsState&, const RowView& cx) const {
    TASTY_SEAT_BODY(ItemRow);
    if (!cx.at.desk)
        return Row{};
    const infra::OptRef<OptionItem> item = cx.at.desk->model().item(item_);
    return item ? item->describe(cx) : Row{};
}

Transition HdOptionsState::ItemRow::select(HdOptionsState&, const RowCx& cx) {
    TASTY_SEAT_BODY(ItemRow);
    if (!cx.at.options)
        return Transition{};
    const infra::OptRef<OptionItem> item = cx.at.options->desk.model().item(item_);
    return item ? item->select(cx) : Transition{};
}

Transition HdOptionsState::ItemRow::step(HdOptionsState&, CycleDir dir, const RowCx& cx) {
    TASTY_SEAT_BODY(ItemRow);
    if (!cx.at.options)
        return Transition{};
    const infra::OptRef<OptionItem> item = cx.at.options->desk.model().item(item_);
    return item ? item->step(dir, cx) : Transition{};
}

Transition HdOptionsState::SheetRow::select(HdOptionsState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(SheetRow);
    if (!cx.at.options)
        return Transition{};
    const infra::OptRef<OptionItem> item = cx.at.options->desk.model().item(item_);
    if (!item || item->disabled)
        return ItemRow::select(s, cx);
    cx.at.options->sheet.open = item_;
    return Transition{};
}

Transition HdOptionsState::AckRow::select(HdOptionsState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(AckRow);
    const Transition t = ItemRow::select(s, cx);
    if (t.kind() != Transition::Kind::CloseAll)
        return t;
    ConfirmPage::Spec ask{};
    ask.title = label_;
    ask.body = kAckBody;
    ask.choices = kAckChoices;

    ask.unasked = ConfirmPage::Unasked::CloseAll;
    return cx.at.ctx.launches.confirm->open(PageId::Confirm, ask);
}

std::optional<RowKey> HdOptionsState::ScreenshotRow::key() const {
    TASTY_SEAT_BODY(ScreenshotRow);
    return plan_key(OptionsPlanRow::Screenshot);
}

Row HdOptionsState::ScreenshotRow::describe(const HdOptionsState&, const RowView&) const {
    TASTY_SEAT_BODY(ScreenshotRow);
    Row r{};
    r.kind = RowKind::Action;
    (void)r.label.assign("Take a screenshot");
    return r;
}

Transition HdOptionsState::ScreenshotRow::select(HdOptionsState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(ScreenshotRow);
    return s.take_screenshot_(cx.at);
}

bool HdOptionsState::ResetRow::shown(const HdOptionsState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(ResetRow);
    return s.reset_.shown(cx);
}

std::optional<RowKey> HdOptionsState::ResetRow::key() const {
    TASTY_SEAT_BODY(ResetRow);
    return plan_key(OptionsPlanRow::Reset);
}

Row HdOptionsState::ResetRow::describe(const HdOptionsState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(ResetRow);
    return s.reset_.describe(cx);
}

Transition HdOptionsState::ResetRow::select(HdOptionsState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(ResetRow);
    return s.reset_.select(cx);
}

std::optional<Transition> HdOptionsState::ResetRow::answer(
    HdOptionsState& s,
    const PopupAnswer& answer,
    PageCall& at
) {
    TASTY_SEAT_BODY(ResetRow);
    const std::optional<bool> said = s.reset_.said(answer);
    if (!said)
        return std::nullopt;
    return *said ? s.reset_yes_(at) : Transition::pop();
}

void HdOptionsState::RowHost::refuse() {
    TASTY_SEAT_BODY(RowHost);
    page_.refuse();
}

proto::FieldValue HdOptionsState::RowHost::field(proto::BitField bits, const PageView& at) const {
    TASTY_SEAT_BODY(RowHost);
    return page_.field(bits, at);
}

void HdOptionsState::RowHost::write_status(
    proto::BitField bits,
    proto::FieldValue value,
    PageCall& at
) {
    TASTY_SEAT_BODY(RowHost);
    page_.write_status(bits, value, at);
}

void HdOptionsState::RowHost::toggle(proto::BitField bits, bool ex, PageCall& at) {
    TASTY_SEAT_BODY(RowHost);
    page_.toggle(bits, ex, at);
}

Transition HdOptionsState::RowHost::open_browser(const OptionItem& row, PageCall& at) {
    TASTY_SEAT_BODY(RowHost);
    return page_.open_browser(row, at);
}

PageId HdOptionsState::RowHost::core_page(CorePage which) const {
    TASTY_SEAT_BODY(RowHost);
    return page_.core_page(which);
}

Transition HdOptionsState::RowHost::open_manual(std::string_view rel, PageCall& at) {
    TASTY_SEAT_BODY(RowHost);
    const infra::OptRef<ReaderLaunch> reader = at.ctx.launches.reader;
    if (rel.empty() || !reader) {
        page_.refuse();
        return Transition{};
    }
    return reader->open(PageId::HdReader, ReaderRequest::pick(rel));
}

}
