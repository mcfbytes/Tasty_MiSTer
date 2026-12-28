// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/hd_table_options_plan.h"

#include <array>
#include <optional>
#include <string>
#include <utility>

#include "app/option_cell.h"
#include "app/picture_place_desk.h"
#include "app/recents/recents_store.h"
#include "app/ui_request.h"
#include "infra/ascii.h"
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
#include "ui/resolved_labels.h"
#include "ui/slot_labels.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;

constexpr std::string_view kTitle = "Core settings";
constexpr std::string_view kSaveHeading = "Core settings";
constexpr std::string_view kActionAsk = "Run this now?";
constexpr std::array<std::string_view, 1> kActionBody{kActionAsk};

bool counted_drive(const app::OptionTable::Row& row) noexcept {
    const cores::OptionRow::FileArm* file = row.decl->file_arm();
    return file != nullptr && file->counted;
}

std::string_view disk_name(const app::OptionTable::Row& row) noexcept {
    static constexpr std::array kBehindTheName{' ', glyph_char(Glyph::Padlock)};
    if (row.current == 0 || row.bare)
        return {};
    return infra::trim_end_matches(
        row.text.view(),
        std::string_view{kBehindTheName.data(), kBehindTheName.size()}
    );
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
            return std::string{plain_label(*declared)};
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
    if (!landed)
        refusals_.add();
}

Row HdTableRows::CycleRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(CycleRow);
    const app::OptionTable::Row& tr = row_at(*owner_.table_, index_);
    Row r{};
    r.kind = RowKind::Value;
    (void)r.label.assign(plain_label(tr.decl->label));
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
    (void)r.label.assign(plain_label(tr.decl->label));
    const bool counted = counted_drive(tr);
    (void)r.value.assign(counted ? disk_name(tr) : tr.text.view());
    r.enabled = counted || !tr.dimmed;
    return r;
}

Transition HdTableRows::FileRow::select(const RowCx&) {
    TASTY_SEAT_BODY(FileRow);
    const app::OptionTable::Row& tr = row_at(*owner_.table_, index_);
    if (counted_drive(tr))
        return owner_.open_browser_(index_);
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

bool HdTableRows::EjectRow::shown() const {
    TASTY_SEAT_BODY(EjectRow);
    return owner_.ctx_.ui_requests.has_value() && row_at(*owner_.table_, index_).current != 0;
}

Row HdTableRows::EjectRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(EjectRow);
    Row r{};
    r.kind = RowKind::Action;
    (void)r.label.assign("Eject ");
    (void)r.label.append(
        infra::trim_end_matches(
            plain_label(row_at(*owner_.table_, index_).decl->label),
            std::string_view{":"}
        )
    );
    return r;
}

Transition HdTableRows::EjectRow::select(const RowCx&) {
    TASTY_SEAT_BODY(EjectRow);
    if (!shown())
        return Transition{};
    owner_.ask_mount_(file_row_slot(row_at(*owner_.table_, index_)), {});
    return Transition{};
}

Row HdTableRows::JoySwapRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(JoySwapRow);
    const app::OptionTable::Row& r = row_at(*owner_.table_, index_);
    Row out{};
    out.kind = RowKind::Value;
    (void)out.label.assign(plain_label(r.decl->label));

    const cores::OptionRow::HostArm* host = r.decl->host_arm();
    if (host != nullptr && r.current < host->values.size())
        (void)out.value.assign(host->values[r.current]);
    out.steps = true;
    out.enabled = !r.dimmed;
    return out;
}

void HdTableRows::JoySwapRow::flip_() {
    const app::OptionTable::Row& r = row_at(*owner_.table_, index_);
    if (r.dimmed) {
        owner_.refusals_.add();
        return;
    }
    (void)owner_.set_option_(index_, proto::FieldValue::flag(r.current == 0));
}

Transition HdTableRows::JoySwapRow::select(const RowCx&) {
    TASTY_SEAT_BODY(JoySwapRow);
    flip_();
    return Transition{};
}

Transition HdTableRows::JoySwapRow::step(CycleDir, const RowCx&) {
    TASTY_SEAT_BODY(JoySwapRow);
    flip_();
    return Transition{};
}

Row HdTableRows::PicturePlaceRow::describe(const RowCx&) const {
    TASTY_SEAT_BODY(PicturePlaceRow);
    const infra::OptRef<app::PicturePlaceDesk> desk = owner_.ctx_.picture;
    Row r{};
    r.kind = RowKind::Action;
    r.enabled = desk && desk->available();

    const cores::OptionRow::HostArm* host = row_at(*owner_.table_, index_).decl->host_arm();
    if (host != nullptr && !host->values.empty()) {
        (void)r.label.assign(
            desk && desk->adjusting() ? host->values.back() : host->values.front()
        );
    }
    return r;
}

Transition HdTableRows::PicturePlaceRow::select(const RowCx&) {
    TASTY_SEAT_BODY(PicturePlaceRow);
    const infra::OptRef<app::PicturePlaceDesk> desk = owner_.ctx_.picture;
    if (!desk || !desk->toggle()) {
        owner_.refusals_.add();
        return Transition{};
    }
    return Transition::close_all();
}

HdTableRows::ActionRow::ActionRow(HdTableRows& owner, proto::OptionRowIndex index)
    : owner_(owner),
      index_(index),
      ask_(
          HdAskRow::Spec{
              .label = plain_label(row_at(*owner.table_, index).decl->label),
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
        (void)owner_.set_option_(index_, proto::FieldValue{});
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
      readout_(spec.readout),
      conf_gen_(spec.env.conf_gen),
      arc_{spec.env.custom_aspect_ratio[0], spec.env.custom_aspect_ratio[1]},
      core_dir_(spec.ctx.session.core_dir.view()),
      file_stem_(spec.env.file_stem) {
    TASTY_SEAT_BODY(HdTableRows);
    build_();
}

HdTableRows::~HdTableRows() = default;

template <class A>
bool HdTableRows::push_op_(const A& op) {
    if (!ctx_.link_tx || !ctx_.link_tx->push(op)) {
        refusals_.add();
        return false;
    }
    return true;
}

bool HdTableRows::set_option_(proto::OptionRowIndex row, proto::FieldValue choice) {
    return push_op_(proto::LinkOp::SetCoreOption{.row = row, .choice = choice});
}

std::unique_ptr<IRow> HdTableRows::link_row_(const cores::OptionRow& d) const {
    const cores::OptionRow::LinkArm* link = d.link_arm();
    if (link == nullptr)
        return nullptr;
    HdPushRow::Spec spec{.label = plain_label(d.label)};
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

std::unique_ptr<IRow> HdTableRows::host_row_(proto::OptionRowIndex index) {
    const cores::OptionRow::HostArm* host = row_at(*table_, index).decl->host_arm();
    if (host == nullptr)
        return nullptr;
    switch (host->host) {
        case cores::OptionRow::Host::JoySwap:
            return std::make_unique<JoySwapRow>(*this, index);
        case cores::OptionRow::Host::PicturePlace:
            return std::make_unique<PicturePlaceRow>(*this, index);
        case cores::OptionRow::Host::None:
        case cores::OptionRow::Host::kCount:
            break;
    }
    return nullptr;
}

void HdTableRows::build_() {
    if (!table_)
        return;
    const app::OptionTable& table = *table_;
    std::optional<std::size_t> last_gap{};
    for (std::uint8_t i = 0; i < table.count; ++i) {
        const app::OptionTable::Row& tr = table.rows[i];
        if (!tr.decl || tr.decl->page != page_)
            continue;
        const cores::OptionRow& d = *tr.decl;
        switch (d.kind()) {
            case cores::OptionRow::Kind::Separator:
                if (plain_label(d.label).empty()) {
                    last_gap = owned_.size();
                    owned_.push_back(std::make_unique<HdSeparatorRow>());
                } else {
                    owned_.push_back(std::make_unique<HdHeaderRow>(plain_label(d.label)));
                }
                break;
            case cores::OptionRow::Kind::Cycle:
                owned_.push_back(std::make_unique<CycleRow>(*this, proto::OptionRowIndex{i}));
                break;
            case cores::OptionRow::Kind::File:
                owned_.push_back(std::make_unique<FileRow>(*this, proto::OptionRowIndex{i}));
                if (counted_drive(tr))
                    owned_.push_back(std::make_unique<EjectRow>(*this, proto::OptionRowIndex{i}));
                break;
            case cores::OptionRow::Kind::Action:
                owned_.push_back(std::make_unique<ActionRow>(*this, proto::OptionRowIndex{i}));
                break;
            case cores::OptionRow::Kind::Host:
                if (std::unique_ptr<IRow> host = host_row_(proto::OptionRowIndex{i}))
                    owned_.push_back(std::move(host));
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
    const std::size_t declared = owned_.size();
    owned_.push_back(std::make_unique<RestartRow>(*this));
    list_rows_(last_gap ? last_gap : std::optional{declared});
}

void HdTableRows::list_rows_(std::optional<std::size_t> last_gap) {
    if (readout_)
        readout_gap_ = std::make_unique<HdSeparatorRow>();
    constexpr std::size_t kReadoutRows = 2;
    refs_.reserve(owned_.size() + (readout_ ? kReadoutRows : 0));
    for (std::size_t i = 0; i < owned_.size(); ++i) {
        if (readout_ && last_gap == i) {
            refs_.emplace_back(*readout_gap_);
            refs_.emplace_back(*readout_);
        }
        refs_.emplace_back(*owned_[i]);
    }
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
    const std::optional<proto::FieldValue>
        next = stepped_choice(*cycle, arc_, proto::FieldValue{tr.current}, dir);
    if (!next) {
        refusals_.add();
        return;
    }

    if (set_option_(index, *next) && cycle->relinks_nic)
        ask_relink_(*next);
    if (cycle->arms_reset)
        armed_ = true;
}

Transition HdTableRows::open_browser_(proto::OptionRowIndex index) {
    if (!ctx_.launches.browser) {
        refusals_.add();
        return Transition{};
    }
    const app::OptionTable::Row& r = row_at(*table_, index);
    pending_slot_ = file_row_slot(r);
    pending_file_ = infra::opt_ref_of(r.decl->file_arm());
    return ctx_.launches.browser->open(
        PageId::Browser,
        file_row_browse(r, core_dir_, {file_stem_.view(), ctx_.slot_starts, conf_gen_}, *this)
    );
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
    if (!landed)
        refusals_.add();
}

void HdTableRows::ask_reset_(proto::ResetEdge edge) {
    if (!ask_core_reset(ctx_.ui_requests, edge, conf_gen_))
        refusals_.add();
}

void HdTableRows::ask_relink_(proto::FieldValue choice) {
    if (!ask_nic_relink(ctx_.ui_requests, choice, conf_gen_))
        refusals_.add();
}

Transition HdTableRows::on_picked(const BrowserEntry& e, std::string_view path) {
    TASTY_SEAT_BODY(HdTableRows);
    if (path.empty()) {
        refusals_.add();
        return Transition::pop();
    }
    if (pending_file_) {
        if (pending_file_->recents
            && ctx_.recents
            && !ctx_.recents->update(
                file_stem_.view(),
                app::recents::RecentsStore::ListId::of(*pending_file_->recents),
                path,
                e.altname
            )) {
            refusals_.add();
        }
        remember_file_pick({file_stem_.view(), ctx_.slot_starts, conf_gen_}, *pending_file_, path);
    }
    ask_mount_(pending_slot_, path);
    return Transition::pop();
}

Transition HdTableRows::on_cancel() {
    TASTY_SEAT_BODY(HdTableRows);
    return Transition::pop();
}

Transition HdTableRows::on_eject() {
    TASTY_SEAT_BODY(HdTableRows);
    if (pending_file_) {
        remember_file_pick({file_stem_.view(), ctx_.slot_starts, conf_gen_}, *pending_file_, {});
    }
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

}
