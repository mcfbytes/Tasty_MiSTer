// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_options_plan.h"

#include <array>
#include <memory>
#include <string>
#include <utility>

#include "app/cmd_verb.h"
#include "app/cmd_verb_sink.h"
#include "app/core_scope.h"
#include "app/ui_request.h"
#include "proto/standard_item.h"
#include "svc/types.h"
#include "ui/config_slots_mode.h"
#include "ui/confirm_launch.h"
#include "ui/confirm_page.h"
#include "ui/core_cell_mirror.h"
#include "ui/core_port.h"
#include "ui/hd_label.h"
#include "ui/hd_rows/hd_separator_row.h"
#include "ui/option_host.h"
#include "ui/options_model.h"
#include "ui/option_item.h"
#include "ui/option_help.h"
#include "ui/options_surface.h"
#include "ui/page_arg.h"
#include "ui/page_ask.h"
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
constexpr std::array<std::string_view, 1> kAckBody{"Done."};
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

    proto::FieldValue field(proto::BitField) const override { return {}; }

    void write_status(proto::BitField, proto::FieldValue) override {}

    void toggle(proto::BitField, bool) override {}

    Transition open_browser(const OptionItem&) override { return Transition{}; }

    PageId core_page(CorePage which) const override {
        asked = which;
        return PageId::None;
    }

    Transition open_manual(std::string_view rel) override {
        refused = refused || rel.empty();
        return Transition{};
    }

    bool refused = false;
    mutable std::optional<CorePage> asked{};
};

infra::OptRef<ConfirmLaunch> confirm_of(const HdOptionsView::Session& s) noexcept {
    return s.ctx ? s.ctx->launches.confirm : infra::OptRef<ConfirmLaunch>{};
}

bool blank(std::string_view s) noexcept {
    return s.find_first_not_of(' ') == s.npos;
}

}

HdOptionsPlan::HdOptionsPlan(
    IOptionsSurface& surface,
    const HdOptionsView::Spec& spec,
    const HdOptionsView::Session& session,
    IValueSheet& sheet
)
    : surface_(surface),
      session_(session),
      host_(surface, session),
      sheet_(sheet),
      placer_(surface.model(), spec.slots, spec.verbs, spec.facts),
      save_(surface, spec.baseline),
      reset_(
          HdAskRow::Spec{
              .label = "Reset to defaults",
              .body = kResetBody,
              .action = reset_action_,
              .confirm = confirm_of(session),
              .key = plan_key(OptionsPlanRow::Reset)
          }
      ),
      about_(HdPushRow::Spec{.label = "About this core", .page = PageId::HdCoreAbout}),
      overrides_(
          HdPushRow::Spec{
              .label = "Overrides for this core",
              .page = PageId::HdSettingsGroup,
              .arg = PageArg{SettingQuery{.arm = SettingQuery::CoreOverrides{}}}
          }
      ),
      video_(HdPushRow::Spec{.label = "Video processing", .page = PageId::HdVideoProc}),
      sound_(
          HdPushRow::Spec{
              .label = "Sound",
              .page = PageId::HdSettingsGroup,
              .arg = PageArg{SettingQuery{
                  .arm = SettingQuery::ByGroup{.group = SettingGroup::Sound}
              }},
              .key = push_row_key(PageId::HdSettingsGroup, SettingGroup::Sound)
          }
      ),
      serial_(HdPushRow::Spec{.label = "Serial & MIDI", .page = PageId::Uart}),
      load_config_(
          HdPushRow::Spec{
              .label = "Load configuration",
              .page = PageId::HdConfigSlots,
              .arg = PageArg{ConfigSlotsMode::Load},
              .key = push_row_key(PageId::HdConfigSlots, ConfigSlotsMode::Load)
          }
      ),
      save_config_(
          HdPushRow::Spec{
              .label = "Save configuration",
              .page = PageId::HdConfigSlots,
              .arg = PageArg{ConfigSlotsMode::Save},
              .key = push_row_key(PageId::HdConfigSlots, ConfigSlotsMode::Save)
          }
      ) {
    TASTY_SEAT_BODY(HdOptionsPlan);
    if (session_.table)
        standard_ = standard_bits_of(*session_.table);
    const bool root = surface_.model().page() == proto::kRootSubmenu;
    if (root)
        quick_();
    options_(root);
    if (root)
        pushes_(spec);
    pinned_group_(root);
}

HdOptionsPlan::Probed HdOptionsPlan::probe_(const OptionItem& it) {
    SelectProbe probe;
    const Transition t = it.select(probe);
    return Probed{.t = t, .refused = probe.refused, .asked = probe.asked};
}

bool HdOptionsPlan::acts_(const OptionItem& it) {
    return !probe_(it).refused;
}

IRow& HdOptionsPlan::own_(std::unique_ptr<IRow> row) {
    owned_.push_back(std::move(row));
    return *owned_.back();
}

IRow& HdOptionsPlan::header_(std::string_view text) {
    const std::string& kept = texts_.emplace_back(text);
    return own_(std::make_unique<HdHeaderRow>(kept));
}

bool HdOptionsPlan::in_quick_block_(const OptionItem& it) const noexcept {
    for (const OptionItem* q : quick_items_) {
        if (q == &it)
            return true;
    }
    return false;
}

std::string HdOptionsPlan::core_name_() const {
    return session_.core.empty() ? std::string{kUnnamedCore} : session_.core;
}

IRow& HdOptionsPlan::option_row_(OptionItem& it) {
    if (!session_.ctx)
        return it;
    if (proto::FieldCount::saturating(it.values.size()).holds(kFirstSheetValue))
        return own_(std::make_unique<SheetRow>(it, sheet_));
    const infra::OptRef<ConfirmLaunch> confirm = confirm_of(session_);
    if (confirm && probe_(it).t.kind() == Transition::Kind::CloseAll)
        return own_(std::make_unique<AckRow>(it, *confirm));
    return it;
}

void HdOptionsPlan::quick_() {
    std::vector<std::reference_wrapper<IRow>> quick;
    if (session_.table) {
        for (const proto::StandardItem standard : kQuickItems) {
            const std::optional<proto::ItemProbe> probe = proto::find_standard_item(
                *session_.table,
                standard
            );
            if (!probe)
                continue;
            for (const std::unique_ptr<OptionItem>& owned : surface_.model().items()) {
                OptionItem& it = *owned;
                if (it.values.empty() || it.bits != probe->bits)
                    continue;
                const bool here = it.drawn_row
                    && it.selectable_index
                    && host_of(placer_.of(it)) == PageId::HdCoreSettings;
                if (here && acts_(it)) {
                    quick_items_.push_back(&it);
                    IRow& row = option_row_(it);
                    note_help_(row, it);
                    quick.emplace_back(row);
                }
                break;
            }
        }
    }
    if (session_.ctx) {
        PageContext& ctx = *session_.ctx;
        std::unique_ptr<IRow> volume = status_setting_row(StatusSetting::CoreVolume, ctx);
        if (volume) {
            IRow& inner = own_(std::move(volume));
            quick.emplace_back(own_(
                std::make_unique<LabelledRow>(
                    inner,
                    core_name_() + std::string{kVolumeTail},
                    plan_key(OptionsPlanRow::CoreVolume)
                )
            ));
        }
        if (ctx.route)
            quick.emplace_back(screenshot_);
    }
    if (quick.empty())
        return;
    refs_.emplace_back(header_(kStandardHeading));
    refs_.insert(refs_.end(), quick.begin(), quick.end());
}

void HdOptionsPlan::options_(bool root) {
    bool lead = root;
    bool gap = false;
    bool section_rows = false;
    std::string heading;
    for (const std::unique_ptr<OptionItem>& owned : surface_.model().items()) {
        OptionItem& it = *owned;
        const Placement p = placer_.of(it);
        has_about_ = has_about_ || host_of(p) == PageId::HdCoreAbout;
        if (!it.drawn_row || host_of(p) != PageId::HdCoreSettings)
            continue;

        if (!it.selectable_index) {
            gap = true;
            const std::string named = hd_label(it.label);
            if (!blank(named))
                heading = named;
            continue;
        }
        if (in_quick_block_(it))
            continue;
        const Probed probed = probe_(it);
        if (probed.refused)
            continue;

        if (root && probed.asked == CorePage::Dips) {
            dip_ = infra::OptRef<OptionItem>{it};
            continue;
        }
        if (lead) {
            refs_.emplace_back(header_(core_name_() + std::string{kOptionsHeadingTail}));
            lead = false;
            section_rows = false;
        }
        if (!heading.empty()) {
            refs_.emplace_back(header_(heading));
            section_rows = false;
        } else if (gap && section_rows) {
            refs_.emplace_back(own_(std::make_unique<HdSeparatorRow>()));
        }
        heading.clear();
        gap = false;
        section_rows = true;
        IRow& row = option_row_(it);
        note_help_(row, it);
        refs_.emplace_back(row);
    }
}

void HdOptionsPlan::note_help_(const IRow& row, const OptionItem& it) {
    if (!standard_)
        return;
    const std::optional<std::string_view> help = option_help_of(
        standard_item_of(*standard_, it.bits)
    );
    if (help)
        helps_.push_back(RowHelp{.row = row, .text = *help});
}

void HdOptionsPlan::pushes_(const HdOptionsView::Spec& spec) {
    if (dip_) {
        refs_.emplace_back(own_(
            std::make_unique<LabelledRow>(
                *dip_,
                std::string{"DIP switches"},
                push_row_key(PageId::HdDips)
            )
        ));
    }
    const infra::OptRef<PageContext>& ctx = session_.ctx;
    if (spec.offers_overrides && ctx && ctx->filters)
        refs_.emplace_back(video_);
    if (ctx && ctx->audio)
        refs_.emplace_back(sound_);
    if (ctx && ctx->core && ctx->core->uart() && ctx->core->uart()->binding.capable())
        refs_.emplace_back(serial_);
    if (spec.mirror) {
        const auto& slots = spec.mirror->config_slot_table();

        if (slots.count != decltype(slots.count){}) {
            refs_.emplace_back(load_config_);
            refs_.emplace_back(save_config_);
        }
    }

    if (ctx && ctx->controllers) {
        const std::string& label = texts_.emplace_back("Define " + core_name_() + " buttons");
        refs_.emplace_back(own_(
            std::make_unique<HdPushRow>(HdPushRow::Spec{
                .label = label,
                .page = PageId::HdDefineWizard,
                .arg = PageArg{svc::KeyHash{}}
            })
        ));
    }
    if (spec.offers_overrides)
        refs_.emplace_back(overrides_);
}

void HdOptionsPlan::pinned_group_(bool root) {

    if (!root && refs_.empty())
        return;
    if (!refs_.empty())
        refs_.emplace_back(own_(std::make_unique<HdSeparatorRow>()));
    refs_.emplace_back(save_);
    pinned_ = 1;
    if (!root)
        return;
    if (session_.ctx) {
        refs_.emplace_back(reset_);
        ++pinned_;
    }
    if (has_about_) {
        refs_.emplace_back(about_);
        ++pinned_;
    }
}

Transition HdOptionsPlan::take_screenshot_() {
    const bool sent = session_.ctx
        && session_.ctx->route
        && session_.ctx->route->on(app::CmdVerb::Screenshot{});
    if (!sent) {
        refusals_.add();
        return Transition{};
    }
    return Transition::close_all();
}

Transition HdOptionsPlan::reset_yes_() {
    const app::UiRequest::ResetCoreDefaults ask{.scope = app::CoreScope{session_.conf_gen}};
    if (!session_.ctx || !push_ask(session_.ctx->ui_requests, ask))
        refusals_.add();
    return Transition::pop();
}

PageId HdOptionsPlan::id() const {
    TASTY_SEAT_BODY(HdOptionsPlan);
    return PageId::HdCoreSettings;
}

std::string_view HdOptionsPlan::title() const {
    TASTY_SEAT_BODY(HdOptionsPlan);
    return surface_.heading();
}

std::span<const std::reference_wrapper<IRow>> HdOptionsPlan::rows() const {
    TASTY_SEAT_BODY(HdOptionsPlan);
    return refs_;
}

RowCx HdOptionsPlan::row_cx() const {
    TASTY_SEAT_BODY(HdOptionsPlan);
    return RowCx{.host = infra::OptRef<IOptionHost>{host_}};
}

Footnote HdOptionsPlan::footnote(const IRow& focused) const {
    TASTY_SEAT_BODY(HdOptionsPlan);
    Footnote note{};
    for (const RowHelp& h : helps_) {
        if (&h.row.get() != &focused)
            continue;
        (void)note.help.assign(h.text);
        break;
    }
    return note;
}

RowCount HdOptionsPlan::pinned() const noexcept {
    TASTY_SEAT_BODY(HdOptionsPlan);
    return RowCount{pinned_};
}

infra::Tally HdOptionsPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdOptionsPlan);
    return refusals_;
}

bool HdOptionsPlan::LabelledRow::shown() const {
    TASTY_SEAT_BODY(LabelledRow);
    return row_.shown();
}

std::optional<RowKey> HdOptionsPlan::LabelledRow::key() const {
    TASTY_SEAT_BODY(LabelledRow);
    return key_ ? key_ : row_.key();
}

Row HdOptionsPlan::LabelledRow::describe(const RowCx& cx) const {
    TASTY_SEAT_BODY(LabelledRow);
    Row r = row_.describe(cx);
    (void)r.label.assign(label_);
    return r;
}

Transition HdOptionsPlan::LabelledRow::select(const RowCx& cx) {
    TASTY_SEAT_BODY(LabelledRow);
    return row_.select(cx);
}

Transition HdOptionsPlan::LabelledRow::step(CycleDir dir, const RowCx& cx) {
    TASTY_SEAT_BODY(LabelledRow);
    return row_.step(dir, cx);
}

std::optional<RowKey> HdOptionsPlan::SheetRow::key() const {
    TASTY_SEAT_BODY(SheetRow);
    return item_.key();
}

Row HdOptionsPlan::SheetRow::describe(const RowCx& cx) const {
    TASTY_SEAT_BODY(SheetRow);
    return item_.describe(cx);
}

Transition HdOptionsPlan::SheetRow::select(const RowCx& cx) {
    TASTY_SEAT_BODY(SheetRow);
    if (item_.disabled)
        return item_.select(cx);
    sheet_.open_sheet(item_);
    return Transition{};
}

Transition HdOptionsPlan::SheetRow::step(CycleDir dir, const RowCx& cx) {
    TASTY_SEAT_BODY(SheetRow);
    return item_.step(dir, cx);
}

HdOptionsPlan::AckRow::AckRow(OptionItem& item, ConfirmLaunch& confirm)
    : item_(item),
      confirm_(confirm),
      label_(hd_label(item.label)) {
    TASTY_SEAT_BODY(AckRow);
}

std::optional<RowKey> HdOptionsPlan::AckRow::key() const {
    TASTY_SEAT_BODY(AckRow);
    return item_.key();
}

Row HdOptionsPlan::AckRow::describe(const RowCx& cx) const {
    TASTY_SEAT_BODY(AckRow);
    return item_.describe(cx);
}

Transition HdOptionsPlan::AckRow::select(const RowCx& cx) {
    TASTY_SEAT_BODY(AckRow);
    const Transition t = item_.select(cx);
    if (t.kind() != Transition::Kind::CloseAll)
        return t;
    ConfirmPage::Spec ask{};
    ask.title = label_;
    ask.body = kAckBody;
    ask.choices = kAckChoices;
    ask.host = infra::opt_ref_of(static_cast<IConfirmHost*>(this));
    return confirm_.open(PageId::Confirm, ask);
}

Transition HdOptionsPlan::AckRow::step(CycleDir dir, const RowCx& cx) {
    TASTY_SEAT_BODY(AckRow);
    return item_.step(dir, cx);
}

Transition HdOptionsPlan::AckRow::on_confirm(RowIndex) {
    TASTY_SEAT_BODY(AckRow);
    return Transition::close_all();
}

Transition HdOptionsPlan::AckRow::on_cancel() {
    TASTY_SEAT_BODY(AckRow);
    return Transition::close_all();
}

std::optional<RowKey> HdOptionsPlan::ScreenshotRow::key() const {
    TASTY_SEAT_BODY(ScreenshotRow);
    return plan_key(OptionsPlanRow::Screenshot);
}

Row HdOptionsPlan::ScreenshotRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(ScreenshotRow);
    Row r{};
    r.kind = RowKind::Action;
    (void)r.label.assign("Take a screenshot");
    return r;
}

Transition HdOptionsPlan::ScreenshotRow::select(const RowCx&) {
    TASTY_SEAT_BODY(ScreenshotRow);
    return plan_.take_screenshot_();
}

void HdOptionsPlan::ReaderHost::refuse() {
    TASTY_SEAT_BODY(ReaderHost);
    page_.refuse();
}

proto::FieldValue HdOptionsPlan::ReaderHost::field(proto::BitField bits) const {
    TASTY_SEAT_BODY(ReaderHost);
    return page_.field(bits);
}

void HdOptionsPlan::ReaderHost::write_status(proto::BitField bits, proto::FieldValue value) {
    TASTY_SEAT_BODY(ReaderHost);
    page_.write_status(bits, value);
}

void HdOptionsPlan::ReaderHost::toggle(proto::BitField bits, bool ex) {
    TASTY_SEAT_BODY(ReaderHost);
    page_.toggle(bits, ex);
}

Transition HdOptionsPlan::ReaderHost::open_browser(const OptionItem& row) {
    TASTY_SEAT_BODY(ReaderHost);
    return page_.open_browser(row);
}

PageId HdOptionsPlan::ReaderHost::core_page(CorePage which) const {
    TASTY_SEAT_BODY(ReaderHost);
    return page_.core_page(which);
}

Transition HdOptionsPlan::ReaderHost::open_manual(std::string_view rel) {
    TASTY_SEAT_BODY(ReaderHost);
    const infra::OptRef<ReaderLaunch> reader = session_.ctx ? session_.ctx->launches.reader
                                                            : infra::OptRef<ReaderLaunch>{};
    if (rel.empty() || !reader) {
        page_.refuse();
        return Transition{};
    }
    return reader->open(PageId::HdReader, ReaderRequest::pick(rel));
}

Transition HdOptionsPlan::ResetAction::on_yes() {
    TASTY_SEAT_BODY(ResetAction);
    return plan_.reset_yes_();
}

}
