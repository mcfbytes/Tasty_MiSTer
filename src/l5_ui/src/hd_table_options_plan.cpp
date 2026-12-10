// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_table_options_plan.h"

#include <array>
#include <optional>
#include <string>
#include <utility>

#include "app/option_cell.h"
#include "app/recents/recents_store.h"
#include "app/ui_request.h"
#include "ui/arc_label.h"
#include "ui/browser_entry.h"
#include "ui/browser_launch.h"
#include "ui/browser_session.h"
#include "ui/build_env.h"
#include "ui/confirm_launch.h"
#include "ui/core_cell_mirror.h"
#include "ui/hd_plan_inputs.h"
#include "ui/hd_rows/hd_action.h"
#include "ui/hd_rows/hd_ask_row.h"
#include "ui/hd_rows/hd_header_row.h"
#include "ui/hd_rows/hd_push_row.h"
#include "ui/hd_rows/hd_separator_row.h"
#include "ui/osd_renderer.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"
#include "ui/slot_labels.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;

constexpr std::string_view kTitle = "Core settings";
constexpr std::string_view kSaveHeading = "Core settings";
constexpr std::string_view kActionAsk = "Run this now?";
constexpr std::array<std::string_view, 1> kActionBody{kActionAsk};

std::string_view trimmed(std::string_view t) noexcept {
    while (!t.empty() && t.front() == ' ')
        t.remove_prefix(1);
    while (!t.empty() && (t.back() == ' ' || t.back() == glyph_char(Glyph::SubmenuArrow)))
        t.remove_suffix(1);
    return t;
}

class ResolvedLabels final : public ISlotLabels {
public:
    ResolvedLabels(const cores::OptionRow::CycleArm& d, const std::string_view (&arc)[2]) noexcept
        : cycle_(&d),
          arc_(&arc) {}

    bool has_label(proto::FieldValue v) const noexcept override {
        return !resolve_arc(cycle_->value_name(v), *arc_).empty();
    }

private:
    const cores::OptionRow::CycleArm* cycle_;
    const std::string_view (*arc_)[2];
};

const app::OptionTable::Row& row_at(
    const app::OptionTable& table,
    proto::OptionRowIndex index
) noexcept {
    return infra::IndexedSpan<const app::OptionTable::Row, proto::OptionRowIndex>{
        table.rows
    }[index];
}

infra::OptRef<const app::OptionTable> option_table_of(const HdPlanInputs& in) noexcept {
    if (!in.mirror)
        return {};
    return infra::OptRef<const app::OptionTable>{in.mirror->option_table()};
}

proto::SubmenuNo page_of(const HdPlanInputs& in) noexcept {
    return in.arg.submenu_or_root().value_or(proto::kRootSubmenu);
}

std::string title_of(const HdPlanInputs& in) {
    const infra::OptRef<const app::OptionTable> table = option_table_of(in);
    if (table) {
        if (const std::optional<std::string_view> declared = table->title(page_of(in)))
            return std::string{trimmed(*declared)};
    }
    return std::string{kTitle};
}

}

HdCoreSaveSurface::HdCoreSaveSurface(
    PageContext& ctx,
    Target target,
    std::string_view heading
) noexcept
    : ctx_(ctx),
      target_(target),
      heading_(heading) {}

void HdCoreSaveSurface::refuse() {
    TASTY_SEAT_BODY(HdCoreSaveSurface);
    refusals_.add();
}

proto::FieldValue HdCoreSaveSurface::field(proto::BitField) const {
    TASTY_SEAT_BODY(HdCoreSaveSurface);
    return proto::FieldValue{};
}

void HdCoreSaveSurface::write_status(proto::BitField, proto::FieldValue) {
    TASTY_SEAT_BODY(HdCoreSaveSurface);
    refusals_.add();
}

void HdCoreSaveSurface::toggle(proto::BitField, bool) {
    TASTY_SEAT_BODY(HdCoreSaveSurface);
    refusals_.add();
}

Transition HdCoreSaveSurface::open_browser(const OptionItem&) {
    TASTY_SEAT_BODY(HdCoreSaveSurface);
    refusals_.add();
    return Transition{};
}

PageId HdCoreSaveSurface::core_page(CorePage) const {
    TASTY_SEAT_BODY(HdCoreSaveSurface);
    return PageId::None;
}

const OptionsModel& HdCoreSaveSurface::model() const {
    TASTY_SEAT_BODY(HdCoreSaveSurface);
    return model_;
}

std::string_view HdCoreSaveSurface::heading() const {
    TASTY_SEAT_BODY(HdCoreSaveSurface);
    return heading_;
}

StatusView HdCoreSaveSurface::live_words() const {
    TASTY_SEAT_BODY(HdCoreSaveSurface);
    return StatusView{};
}

Transition HdCoreSaveSurface::open_recents(const OptionItem&) {
    TASTY_SEAT_BODY(HdCoreSaveSurface);
    refusals_.add();
    return Transition{};
}

void HdCoreSaveSurface::save_config() {
    TASTY_SEAT_BODY(HdCoreSaveSurface);
    const bool landed = target_ == Target::Dips
        ? push_ask(ctx_.ui_requests, app::UiRequest::SaveDips{})
        : push_ask(ctx_.ui_requests, app::UiRequest::SaveConfig{});
    if (!landed) {
        refusals_.add();
        return;
    }
    saves_.add();
}

Row HdTableRows::CycleRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(CycleRow);
    const app::OptionTable::Row& tr = row_at(*owner_.table_, index_);
    Row r{};
    r.kind = RowKind::Value;
    (void)r.label.assign(trimmed(tr.decl->label));
    (void)r.value.assign(owner_.cycle_value_(index_));
    r.steps = true;
    r.enabled = !tr.dimmed;
    return r;
}

Transition HdTableRows::CycleRow::select(const RowCx&) {
    TASTY_SEAT_BODY(CycleRow);
    owner_.step_cycle_(index_, CycleDir::Next);
    return Transition{};
}

Transition HdTableRows::CycleRow::step(CycleDir dir, const RowCx&) {
    TASTY_SEAT_BODY(CycleRow);
    owner_.step_cycle_(index_, dir);
    return Transition{};
}

Row HdTableRows::FileRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(FileRow);
    const app::OptionTable::Row& tr = row_at(*owner_.table_, index_);
    Row r{};
    r.kind = RowKind::Action;
    (void)r.label.assign(trimmed(tr.decl->label));
    (void)r.value.assign(tr.text.view());
    r.enabled = !tr.dimmed;
    return r;
}

Transition HdTableRows::FileRow::select(const RowCx&) {
    TASTY_SEAT_BODY(FileRow);
    const app::OptionTable::Row& tr = row_at(*owner_.table_, index_);
    if (tr.dimmed) {
        owner_.refusals_.add();
        return Transition{};
    }
    const cores::OptionRow::FileArm* file = tr.decl->file_arm();
    if (file != nullptr && file->ejects_on_select && tr.current != 0) {
        owner_.ask_mount_(file->slot, {});
        return Transition{};
    }
    return owner_.open_browser_(index_);
}

Row HdTableRows::HostRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(HostRow);
    const cores::OptionRow& d = *row_at(*owner_.table_, index_).decl;
    Row r{};
    r.kind = RowKind::Value;
    (void)r.label.assign(trimmed(d.label));
    const cores::OptionRow::HostArm* host = d.host_arm();

    if (host != nullptr && !host->values.empty())
        (void)r.value.assign(host->values.front());
    r.enabled = false;
    return r;
}

Transition HdTableRows::HostRow::select(const RowCx&) {
    TASTY_SEAT_BODY(HostRow);
    owner_.refusals_.add();
    return Transition{};
}

HdTableRows::ActionRow::ActionRow(HdTableRows& owner, proto::OptionRowIndex index)
    : owner_(owner),
      index_(index),
      ask_(
          HdAskRow::Spec{
              .label = trimmed(row_at(*owner.table_, index).decl->label),
              .body = kActionBody,
              .action = *this,
              .confirm = owner.ctx_.launches.confirm
          }
      ) {}

bool HdTableRows::ActionRow::shown() const {
    TASTY_SEAT_BODY(ActionRow);
    return ask_.shown();
}

Row HdTableRows::ActionRow::describe(const RowCx& cx) const {
    TASTY_SEAT_BODY(ActionRow);
    return ask_.describe(cx);
}

Transition HdTableRows::ActionRow::select(const RowCx& cx) {
    TASTY_SEAT_BODY(ActionRow);
    return ask_.select(cx);
}

Transition HdTableRows::ActionRow::on_yes() {
    TASTY_SEAT_BODY(ActionRow);
    const cores::OptionRow::ActionArm* a = row_at(*owner_.table_, index_).decl->action_arm();
    if (a != nullptr && a->core_act) {
        owner_.set_option_(index_, proto::FieldValue{});
        if (a->arms_reset)
            owner_.armed_ = true;
        return Transition::pop();
    }
    if (a == nullptr || a->reset_act == cores::OptionRow::ResetAct::None) {
        owner_.refusals_.add();
        return Transition::pop();
    }
    owner_.ask_reset_(
        proto::ResetEdge::option_action(a->reset_act == cores::OptionRow::ResetAct::Cold)
    );
    return Transition::close_all();
}

bool HdTableRows::RestartRow::shown() const {
    TASTY_SEAT_BODY(RestartRow);
    return owner_.armed_;
}

Row HdTableRows::RestartRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(RestartRow);
    Row r{};
    r.kind = RowKind::Action;
    (void)r.label.assign("Restart to apply");
    return r;
}

Transition HdTableRows::RestartRow::select(const RowCx&) {
    TASTY_SEAT_BODY(RestartRow);
    owner_.armed_ = false;
    owner_.ask_reset_(proto::ResetEdge::option_settle());
    return Transition::close_all();
}

HdTableRows::HdTableRows(const Spec& spec)
    : ctx_(spec.ctx),
      table_(spec.table),
      page_(spec.page),
      mt32_present_(spec.mt32_present),
      conf_gen_(spec.env.conf_gen),
      arc_{spec.env.custom_aspect_ratio[0], spec.env.custom_aspect_ratio[1]},
      core_dir_(spec.ctx.session.core_dir.view()) {
    TASTY_SEAT_BODY(HdTableRows);
    build_();
}

HdTableRows::~HdTableRows() = default;

template <class A>
void HdTableRows::push_op_(const A& op) {
    if (!ctx_.link_tx || !ctx_.link_tx->push(op)) {
        refusals_.add();
        return;
    }
    published_.add();
}

void HdTableRows::set_option_(proto::OptionRowIndex row, proto::FieldValue choice) {
    push_op_(proto::LinkOp::SetCoreOption{.row = row, .choice = choice});
}

std::unique_ptr<IRow> HdTableRows::link_row_(const cores::OptionRow& d) const {
    const cores::OptionRow::LinkArm* link = d.link_arm();
    if (link == nullptr)
        return nullptr;
    HdPushRow::Spec spec{.label = trimmed(d.label)};
    switch (link->link) {
        case cores::OptionRow::Link::SubPage:
            if (!table_->holds_page(link->link_page))
                return nullptr;
            spec.page = PageId::HdTableSettings;
            spec.arg = PageArg{link->link_page};
            break;
        case cores::OptionRow::Link::LoadConfig:
            spec.page = PageId::HdConfigSlots;
            spec.arg = PageArg{ConfigSlotsMode::Load};
            break;
        case cores::OptionRow::Link::SaveConfig:
            spec.page = PageId::HdConfigSlots;
            spec.arg = PageArg{ConfigSlotsMode::Save};
            break;
        case cores::OptionRow::Link::Mt32Pi:
            if (!mt32_present_ || !table_->holds_page(link->link_page))
                return nullptr;
            spec.page = PageId::Mt32Pi;
            spec.arg = PageArg{link->link_page};
            break;
        case cores::OptionRow::Link::None:
        case cores::OptionRow::Link::kCount:
            return nullptr;
    }
    return std::make_unique<HdPushRow>(spec);
}

void HdTableRows::build_() {
    if (!table_)
        return;
    const app::OptionTable& table = *table_;
    for (std::uint8_t i = 0; i < table.count; ++i) {
        const app::OptionTable::Row& tr = table.rows[i];
        if (!tr.decl || tr.decl->page != page_)
            continue;
        const cores::OptionRow& d = *tr.decl;
        switch (d.kind()) {
            case cores::OptionRow::Kind::Separator:
                if (trimmed(d.label).empty()) {
                    owned_.push_back(std::make_unique<HdSeparatorRow>());
                } else {
                    owned_.push_back(std::make_unique<HdHeaderRow>(trimmed(d.label)));
                }
                break;
            case cores::OptionRow::Kind::Cycle:
                owned_.push_back(std::make_unique<CycleRow>(*this, proto::OptionRowIndex{i}));
                break;
            case cores::OptionRow::Kind::File:
                owned_.push_back(std::make_unique<FileRow>(*this, proto::OptionRowIndex{i}));
                break;
            case cores::OptionRow::Kind::Action:
                owned_.push_back(std::make_unique<ActionRow>(*this, proto::OptionRowIndex{i}));
                break;
            case cores::OptionRow::Kind::Host:
                owned_.push_back(std::make_unique<HostRow>(*this, proto::OptionRowIndex{i}));
                break;
            case cores::OptionRow::Kind::Link:
                if (std::unique_ptr<IRow> link = link_row_(d))
                    owned_.push_back(std::move(link));
                break;
            case cores::OptionRow::Kind::kCount:
                break;
        }
    }
    if (owned_.empty())
        return;
    owned_.push_back(std::make_unique<RestartRow>(*this));
    refs_.reserve(owned_.size());
    for (const std::unique_ptr<IRow>& row : owned_)
        refs_.emplace_back(*row);
}

proto::FieldValue HdTableRows::drawn_choice_(proto::OptionRowIndex index) const {
    const app::OptionTable::Row& r = row_at(*table_, index);
    const cores::OptionRow::CycleArm* d = r.decl->cycle_arm();
    if (d == nullptr)
        return {};
    const proto::FieldCount choices = d->choice_count();
    if (choices == proto::FieldCount{})
        return {};
    return choice_slot(ResolvedLabels{*d, arc_}, proto::FieldValue{r.current}, choices);
}

std::string HdTableRows::cycle_value_(proto::OptionRowIndex index) const {
    const app::OptionTable::Row& r = row_at(*table_, index);
    const cores::OptionRow::CycleArm* d = r.decl->cycle_arm();
    if (d == nullptr)
        return {};
    const std::string resolved = resolve_arc(r.text.view(), arc_);
    return resolved.empty() ? resolve_arc(d->value_name(drawn_choice_(index)), arc_) : resolved;
}

void HdTableRows::step_cycle_(proto::OptionRowIndex index, CycleDir dir) {
    const app::OptionTable::Row& tr = row_at(*table_, index);
    const cores::OptionRow::CycleArm* cycle = tr.decl->cycle_arm();
    if (cycle == nullptr) {
        refusals_.add();
        return;
    }
    const proto::FieldCount choices = cycle->choice_count();
    if (choices == proto::FieldCount{}) {
        refusals_.add();
        return;
    }
    const ResolvedLabels labels{*cycle, arc_};
    const proto::FieldCount slots = proto::FieldCount::saturating(cycle->values.size());
    const proto::FieldValue cur = choice_slot(labels, proto::FieldValue{tr.current}, slots);
    const bool back = dir == CycleDir::Back;
    proto::FieldValue next = back ? cur.cycled_back(choices) : cur.cycled_forward(choices);
    if (!back) {
        next = choice_slot(labels, next, slots);
    } else {
        for (proto::FieldValue i{}; choices.holds(i) && !labels.has_label(next);
             i = i.cycled_forward(choices)) {
            next = next.wrapped_back(choices);
        }
        if (!labels.has_label(next))
            next = cur;
    }
    set_option_(index, next);
    if (cycle->arms_reset)
        armed_ = true;
}

Transition HdTableRows::open_browser_(proto::OptionRowIndex index) {
    if (!ctx_.launches.browser) {
        refusals_.add();
        return Transition{};
    }
    const app::OptionTable::Row& r = row_at(*table_, index);
    const cores::OptionRow::FileArm* file = r.decl->file_arm();
    const proto::IoIndex slot = file != nullptr ? file->slot : proto::IoIndex{};
    BrowserSession::Request req;
    req.extensions = std::string(r.ext.view());
    req.scan.include_dirs = true;
    req.policy.eject_on_backspace = file != nullptr && file->browse_unmount;
    req.games_dir = core_dir_;
    req.recents_core = core_dir_;
    req.recents = app::recents::RecentsStore::ListId::of(proto::FileRowId::mount(slot));
    req.host = infra::opt_ref_of(static_cast<IBrowserHost*>(this));
    pending_slot_ = slot;
    return ctx_.launches.browser->open(PageId::Browser, std::move(req));
}

void HdTableRows::ask_mount_(proto::IoIndex slot, std::string_view path) {
    const app::CoreScope scope{conf_gen_};
    const bool landed = path.empty()
        ? push_ask(ctx_.ui_requests, app::UiRequest::UnmountImage{.index = slot, .scope = scope})
        : push_ask(
              ctx_.ui_requests,
              app::UiRequest::MountImage{.index = slot, .scope = scope},
              path
          );
    if (!landed) {
        refusals_.add();
        return;
    }
    published_.add();
}

void HdTableRows::ask_reset_(proto::ResetEdge edge) {
    const app::UiRequest::ResetCore req{.edge = edge, .scope = app::CoreScope{conf_gen_}};
    if (!push_ask(ctx_.ui_requests, req)) {
        refusals_.add();
        return;
    }
    published_.add();
}

Transition HdTableRows::on_picked(const BrowserEntry& e, std::string_view path) {
    TASTY_SEAT_BODY(HdTableRows);
    if (path.empty()) {
        refusals_.add();
        return Transition::pop();
    }
    const app::recents::RecentsStore::ListId id = app::recents::RecentsStore::ListId::of(
        proto::FileRowId::mount(pending_slot_)
    );
    if (ctx_.recents && !ctx_.recents->update(core_dir_, id, path, e.altname))
        refusals_.add();
    ask_mount_(pending_slot_, path);
    return Transition::pop();
}

Transition HdTableRows::on_cancel() {
    TASTY_SEAT_BODY(HdTableRows);
    return Transition::pop();
}

Transition HdTableRows::on_eject() {
    TASTY_SEAT_BODY(HdTableRows);
    ask_mount_(pending_slot_, {});
    return Transition::pop();
}

HdTableOptionsPlan::HdTableOptionsPlan(const HdPlanInputs& in)
    : title_(title_of(in)),
      table_(
          HdTableRows::Spec{
              .ctx = in.ctx,
              .table = option_table_of(in),
              .page = page_of(in),
              .env = in.env,
              .mt32_present = in.env.hdmask.intersects(kMt32Present)
          }
      ),
      save_host_(in.ctx, HdCoreSaveSurface::Target::Config, kSaveHeading),
      save_row_(save_host_, save_host_.baseline()) {
    TASTY_SEAT_BODY(HdTableOptionsPlan);
    any_ = !table_.rows().empty();
    refs_.assign(table_.rows().begin(), table_.rows().end());
    refs_.emplace_back(gap_gate_);
    refs_.emplace_back(save_gate_);
}

PageId HdTableOptionsPlan::id() const {
    TASTY_SEAT_BODY(HdTableOptionsPlan);
    return PageId::HdTableSettings;
}

std::string_view HdTableOptionsPlan::title() const {
    TASTY_SEAT_BODY(HdTableOptionsPlan);
    return title_;
}

std::span<const std::reference_wrapper<IRow>> HdTableOptionsPlan::rows() const {
    TASTY_SEAT_BODY(HdTableOptionsPlan);
    return refs_;
}

RowCount HdTableOptionsPlan::pinned() const noexcept {
    TASTY_SEAT_BODY(HdTableOptionsPlan);
    return kOneRow;
}

infra::Tally HdTableOptionsPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdTableOptionsPlan);
    return table_.refusals().sum(save_host_.refusals());
}

infra::Tally HdTableOptionsPlan::commands_published() const noexcept {
    TASTY_SEAT_BODY(HdTableOptionsPlan);
    return table_.commands_published().sum(save_host_.saves());
}

}
