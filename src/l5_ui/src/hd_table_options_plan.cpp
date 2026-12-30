// SPDX-License-Identifier: GPL-3.0-or-later
#include "infra/opt_ref.h"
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
#include "ui/hd_plan_inputs.h"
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

proto::SubmenuNo page_of(const HdPlanInputs& in) noexcept {
    return in.arg.submenu_or_root().value_or(proto::kRootSubmenu);
}

std::string title_of(const HdPlanInputs& in) {
    if (const std::optional<std::string_view> declared = in.at.menu.options.title(page_of(in)))
        return std::string{plain_label(*declared)};
    return std::string{kTitle};
}

}

HdCoreSaveSurface::HdCoreSaveSurface(Target target, std::string_view heading) noexcept
    : target_(target),
      heading_(heading) {}

void HdCoreSaveSurface::refuse() {
    TASTY_SEAT_BODY(HdCoreSaveSurface);
    refusals_.add();
}

proto::FieldValue HdCoreSaveSurface::field(proto::BitField, const PageView&) const {
    TASTY_SEAT_BODY(HdCoreSaveSurface);
    return proto::FieldValue{};
}

void HdCoreSaveSurface::write_status(proto::BitField, proto::FieldValue, PageCall&) {
    TASTY_SEAT_BODY(HdCoreSaveSurface);
    refusals_.add();
}

void HdCoreSaveSurface::toggle(proto::BitField, bool, PageCall&) {
    TASTY_SEAT_BODY(HdCoreSaveSurface);
    refusals_.add();
}

Transition HdCoreSaveSurface::open_browser(const OptionItem&, PageCall&) {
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

bool HdCoreSaveSurface::unsaved(const PageView&) const {
    TASTY_SEAT_BODY(HdCoreSaveSurface);
    return false;
}

Transition HdCoreSaveSurface::open_recents(const OptionItem&, PageCall&) {
    TASTY_SEAT_BODY(HdCoreSaveSurface);
    refusals_.add();
    return Transition{};
}

void HdCoreSaveSurface::save_config(PageCall& at) {
    TASTY_SEAT_BODY(HdCoreSaveSurface);
    const bool landed = target_ == Target::Dips
        ? push_ask(at.ctx.ui_requests, app::UiRequest::SaveDips{})
        : push_ask(at.ctx.ui_requests, app::UiRequest::SaveConfig{});
    if (!landed)
        refusals_.add();
}

Row HdTableState::CycleRow::describe(const HdTableState& s, const RowView& cx) const {
    TASTY_SEAT_BODY(CycleRow);
    const app::OptionTable::Row& tr = row_at(cx.at.menu.options, index_);
    Row r{};
    r.kind = RowKind::Value;
    (void)r.label.assign(plain_label(tr.decl->label));
    (void)r.value.assign(s.cycle_value_(index_, cx.at));
    r.steps = true;
    r.enabled = !tr.dimmed;
    return r;
}

Transition HdTableState::CycleRow::select(HdTableState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(CycleRow);
    s.step_cycle_(index_, CycleDir::Next, cx.at);
    return Transition{};
}

Transition HdTableState::CycleRow::step(HdTableState& s, CycleDir dir, const RowCx& cx) {
    TASTY_SEAT_BODY(CycleRow);
    s.step_cycle_(index_, dir, cx.at);
    return Transition{};
}

Row HdTableState::FileRow::describe(const HdTableState&, const RowView& cx) const {
    TASTY_SEAT_BODY(FileRow);
    const app::OptionTable::Row& tr = row_at(cx.at.menu.options, index_);
    Row r{};
    r.kind = RowKind::Action;
    (void)r.label.assign(plain_label(tr.decl->label));
    const bool counted = counted_drive(tr);
    (void)r.value.assign(counted ? disk_name(tr) : tr.text.view());
    r.enabled = counted || !tr.dimmed;
    return r;
}

Transition HdTableState::FileRow::select(HdTableState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(FileRow);
    const app::OptionTable::Row& tr = row_at(cx.at.menu.options, index_);
    if (counted_drive(tr))
        return s.open_browser_(index_, cx.at);
    if (tr.dimmed) {
        s.refusals_.add();
        return Transition{};
    }
    const cores::OptionRow::FileArm* file = tr.decl->file_arm();
    if (file != nullptr && file->ejects_on_select && tr.current != 0) {
        s.ask_mount_(file->slot, {}, cx.at);
        return Transition{};
    }
    return s.open_browser_(index_, cx.at);
}

bool HdTableState::EjectRow::shown(const HdTableState&, const RowView& cx) const {
    TASTY_SEAT_BODY(EjectRow);
    return cx.at.ctx.ui_requests.has_value() && row_at(cx.at.menu.options, index_).current != 0;
}

Row HdTableState::EjectRow::describe(const HdTableState&, const RowView& cx) const {
    TASTY_SEAT_BODY(EjectRow);
    Row r{};
    r.kind = RowKind::Action;
    (void)r.label.assign("Eject ");
    (void)r.label.append(
        infra::trim_end_matches(
            plain_label(row_at(cx.at.menu.options, index_).decl->label),
            std::string_view{":"}
        )
    );
    return r;
}

Transition HdTableState::EjectRow::select(HdTableState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(EjectRow);
    if (!shown(s, cx.view()))
        return Transition{};
    s.ask_mount_(file_row_slot(row_at(cx.at.menu.options, index_)), {}, cx.at);
    return Transition{};
}

Row HdTableState::JoySwapRow::describe(const HdTableState&, const RowView& cx) const {
    TASTY_SEAT_BODY(JoySwapRow);
    const app::OptionTable::Row& r = row_at(cx.at.menu.options, index_);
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

void HdTableState::JoySwapRow::flip_(HdTableState& s, PageCall& at) {
    const app::OptionTable::Row& r = row_at(at.menu.options, index_);
    if (r.dimmed) {
        s.refusals_.add();
        return;
    }
    (void)s.set_option_(index_, proto::FieldValue::flag(r.current == 0), at);
}

Transition HdTableState::JoySwapRow::select(HdTableState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(JoySwapRow);
    flip_(s, cx.at);
    return Transition{};
}

Transition HdTableState::JoySwapRow::step(HdTableState& s, CycleDir, const RowCx& cx) {
    TASTY_SEAT_BODY(JoySwapRow);
    flip_(s, cx.at);
    return Transition{};
}

Row HdTableState::PicturePlaceRow::describe(const HdTableState&, const RowView& cx) const {
    TASTY_SEAT_BODY(PicturePlaceRow);
    const infra::OptRef<app::PicturePlaceDesk> desk = cx.at.ctx.picture;
    Row r{};
    r.kind = RowKind::Action;
    r.enabled = desk && desk->available();

    const cores::OptionRow::HostArm* host = row_at(cx.at.menu.options, index_).decl->host_arm();
    if (host != nullptr && !host->values.empty()) {
        (void)r.label.assign(
            desk && desk->adjusting() ? host->values.back() : host->values.front()
        );
    }
    return r;
}

Transition HdTableState::PicturePlaceRow::select(HdTableState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(PicturePlaceRow);
    const infra::OptRef<app::PicturePlaceDesk> desk = cx.at.ctx.picture;
    if (!desk || !desk->toggle()) {
        s.refusals_.add();
        return Transition{};
    }
    return Transition::close_all();
}

HdTableState::ActionRow::ActionRow(proto::OptionRowIndex index, const PageView& at)
    : index_(index),
      ask_(
          HdAskRow::Spec{
              .label = plain_label(row_at(at.menu.options, index).decl->label),
              .body = kActionBody,
              .offered = at.ctx.launches.confirm.has_value()
          }
      ) {
    TASTY_SEAT_BODY(ActionRow);
}

bool HdTableState::ActionRow::shown(const HdTableState&, const RowView& cx) const {
    TASTY_SEAT_BODY(ActionRow);
    return ask_.shown(cx);
}

Row HdTableState::ActionRow::describe(const HdTableState&, const RowView& cx) const {
    TASTY_SEAT_BODY(ActionRow);
    return ask_.describe(cx);
}

Transition HdTableState::ActionRow::select(HdTableState&, const RowCx& cx) {
    TASTY_SEAT_BODY(ActionRow);
    return ask_.select(cx);
}

std::optional<Transition> HdTableState::ActionRow::answer(
    HdTableState& s,
    const PopupAnswer& answer,
    PageCall& at
) {
    TASTY_SEAT_BODY(ActionRow);
    const std::optional<bool> said = ask_.said(answer);
    if (!said)
        return std::nullopt;
    return *said ? on_yes_(s, at) : Transition::pop();
}

Transition HdTableState::ActionRow::on_yes_(HdTableState& s, PageCall& at) const {
    TASTY_SEAT_BODY(ActionRow);
    const cores::OptionRow::ActionArm* a = row_at(at.menu.options, index_).decl->action_arm();
    if (a != nullptr && a->core_act) {
        (void)s.set_option_(index_, proto::FieldValue{}, at);
        if (a->arms_reset)
            s.armed_ = true;
        return Transition::pop();
    }
    if (a == nullptr || a->reset_act == cores::OptionRow::ResetAct::None) {
        s.refusals_.add();
        return Transition::pop();
    }
    s.ask_reset_(
        proto::ResetEdge::option_action(a->reset_act == cores::OptionRow::ResetAct::Cold),
        at
    );
    return Transition::close_all();
}

bool HdTableState::RestartRow::shown(const HdTableState& s, const RowView&) const {
    TASTY_SEAT_BODY(RestartRow);
    return s.armed_;
}

Row HdTableState::RestartRow::describe(const HdTableState&, const RowView&) const {
    TASTY_SEAT_BODY(RestartRow);
    Row r{};
    r.kind = RowKind::Action;
    (void)r.label.assign("Restart to apply");
    return r;
}

Transition HdTableState::RestartRow::select(HdTableState& s, const RowCx& cx) {
    TASTY_SEAT_BODY(RestartRow);
    s.armed_ = false;
    s.ask_reset_(proto::ResetEdge::option_settle(), cx.at);
    return Transition::close_all();
}

HdTableState::HdTableState(const BuildEnv& env, PageCall& at)
    : conf_gen_(env.conf_gen),
      arc_{env.custom_aspect_ratio},
      core_dir_(at.ctx.session.core_dir.view()),
      file_stem_(env.file_stem) {
    TASTY_SEAT_BODY(HdTableState);
}

HdTableRows::HdTableRows(const Spec& spec, PageCall& at)
    : page_(spec.page),
      mt32_present_(spec.mt32_present),
      state_(spec.env, at) {
    TASTY_SEAT_BODY(HdTableRows);
    if (spec.readout)
        set_readout(spec.readout->value);
    const std::optional<RowIndex> last_gap = build_(at);
    if (list_.size() != RowCount{})
        close_list_(last_gap, spec.readout);
}

bool HdTableRows::row_shown(RowIndex i, const PageView& at) const {
    TASTY_SEAT_BODY(HdTableRows);
    return list_.shown(i, state_, RowView{.at = at});
}

app::hd::PageDescription::Row HdTableRows::row_describe(RowIndex i, const PageView& at) const {
    TASTY_SEAT_BODY(HdTableRows);
    return list_.describe(i, state_, RowView{.at = at});
}

Transition HdTableRows::row_select(RowIndex i, PageCall& at) {
    TASTY_SEAT_BODY(HdTableRows);
    return list_.select(i, state_, RowCx{.at = at});
}

Transition HdTableRows::row_step(RowIndex i, CycleDir dir, PageCall& at) {
    TASTY_SEAT_BODY(HdTableRows);
    return list_.step(i, dir, state_, RowCx{.at = at});
}

std::optional<Transition> HdTableRows::row_answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(HdTableRows);
    return list_.answer(state_, answer, at);
}

void HdTableRows::set_readout(std::string_view value) noexcept {
    TASTY_SEAT_BODY(HdTableRows);
    (void)state_.readout_.assign(value);
}

app::hd::PageDescription::Row HdTableState::ReadoutRow::describe(
    const HdTableState& s,
    const RowView&
) const {
    TASTY_SEAT_BODY(ReadoutRow);
    app::hd::PageDescription::Row r = app::hd::PageDescription::Row::of(
        app::hd::PageDescription::RowKind::Value,
        label_
    );
    r.value = s.readout_;
    return r;
}

Transition HdTableState::ReadoutRow::select(HdTableState&, const RowCx&) {
    TASTY_SEAT_BODY(ReadoutRow);
    return Transition{};
}

template <class A>
bool HdTableState::push_op_(const A& op, PageCall& at) {
    if (!at.ctx.link_tx || !at.ctx.link_tx->push(op)) {
        refusals_.add();
        return false;
    }
    return true;
}

bool HdTableState::set_option_(proto::OptionRowIndex row, proto::FieldValue choice, PageCall& at) {
    return push_op_(proto::LinkOp::SetCoreOption{.row = row, .choice = choice}, at);
}

std::unique_ptr<IRow> HdTableRows::link_row_(const cores::OptionRow& d, const PageView& at) const {
    const cores::OptionRow::LinkArm* link = d.link_arm();
    if (link == nullptr)
        return nullptr;
    HdPushRow::Spec spec{.label = plain_label(d.label)};
    switch (link->link) {
        case cores::OptionRow::Link::SubPage:
            if (!at.menu.options.holds_page(link->link_page))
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
            if (!mt32_present_ || !at.menu.options.holds_page(link->link_page))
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

std::unique_ptr<IStateRow<HdTableState>> HdTableRows::host_row_(
    proto::OptionRowIndex index,
    PageCall& at
) {
    const cores::OptionRow::HostArm* host = row_at(at.menu.options, index).decl->host_arm();
    if (host == nullptr)
        return nullptr;
    switch (host->host) {
        case cores::OptionRow::Host::JoySwap:
            return std::make_unique<HdTableState::JoySwapRow>(index);
        case cores::OptionRow::Host::PicturePlace:
            return std::make_unique<HdTableState::PicturePlaceRow>(index);
        case cores::OptionRow::Host::None:
        case cores::OptionRow::Host::kCount:
            break;
    }
    return nullptr;
}

std::optional<RowIndex> HdTableRows::build_(PageCall& at) {
    std::optional<RowIndex> last_gap{};
    if (!page_)
        return last_gap;
    const app::OptionTable& table = at.menu.options;
    for (std::uint8_t i = 0; i < table.count; ++i) {
        const app::OptionTable::Row& tr = table.rows[i];
        if (!tr.decl || tr.decl->page != *page_)
            continue;
        const cores::OptionRow& d = *tr.decl;
        switch (d.kind()) {
            case cores::OptionRow::Kind::Separator:
                if (plain_label(d.label).empty()) {
                    last_gap = row_after(list_.size());
                    list_.add(std::make_unique<HdSeparatorRow>());
                } else {
                    list_.add(std::make_unique<HdHeaderRow>(plain_label(d.label)));
                }
                break;
            case cores::OptionRow::Kind::Cycle:
                list_.add(std::make_unique<HdTableState::CycleRow>(proto::OptionRowIndex{i}));
                break;
            case cores::OptionRow::Kind::File:
                list_.add(std::make_unique<HdTableState::FileRow>(proto::OptionRowIndex{i}));
                if (counted_drive(tr))
                    list_.add(std::make_unique<HdTableState::EjectRow>(proto::OptionRowIndex{i}));
                break;
            case cores::OptionRow::Kind::Action:
                list_.add(
                    std::make_unique<HdTableState::ActionRow>(proto::OptionRowIndex{i}, at.view())
                );
                break;
            case cores::OptionRow::Kind::Host:
                if (std::unique_ptr<IStateRow<HdTableState>> host = host_row_(
                        proto::OptionRowIndex{i},
                        at
                    ))
                    list_.add(std::move(host));
                break;
            case cores::OptionRow::Kind::Link:
                if (std::unique_ptr<IRow> link = link_row_(d, at.view()))
                    list_.add(std::move(link));
                break;
            case cores::OptionRow::Kind::kCount:
                break;
        }
    }
    return last_gap;
}

void HdTableRows::close_list_(
    std::optional<RowIndex> last_gap,
    const std::optional<Readout>& readout
) {
    TASTY_SEAT_BODY(HdTableRows);
    const RowIndex declared = row_after(list_.size());
    list_.add(std::make_unique<HdTableState::RestartRow>());
    if (!readout)
        return;
    const RowIndex gap = last_gap.value_or(declared);
    list_.insert(gap, std::make_unique<HdSeparatorRow>());
    list_.insert(gap.next(), std::make_unique<HdTableState::ReadoutRow>(readout->label));
}

proto::FieldValue HdTableState::drawn_choice_(
    proto::OptionRowIndex index,
    const PageView& at
) const {
    const app::OptionTable::Row& r = row_at(at.menu.options, index);
    const cores::OptionRow::CycleArm* d = r.decl->cycle_arm();
    if (d == nullptr)
        return {};
    const proto::FieldCount choices = d->choice_count();
    if (choices == proto::FieldCount{})
        return {};
    return choice_slot(ResolvedLabels{*d, arc_.views().arc}, proto::FieldValue{r.current}, choices);
}

std::string HdTableState::cycle_value_(proto::OptionRowIndex index, const PageView& at) const {
    const app::OptionTable::Row& r = row_at(at.menu.options, index);
    const cores::OptionRow::CycleArm* d = r.decl->cycle_arm();
    if (d == nullptr)
        return {};
    const std::string resolved = resolve_arc(r.text.view(), arc_.views().arc);
    return resolved.empty() ? resolve_arc(d->value_name(drawn_choice_(index, at)), arc_.views().arc)
                            : resolved;
}

void HdTableState::step_cycle_(proto::OptionRowIndex index, CycleDir dir, PageCall& at) {
    const app::OptionTable::Row& tr = row_at(at.menu.options, index);
    const cores::OptionRow::CycleArm* cycle = tr.decl->cycle_arm();
    if (cycle == nullptr) {
        refusals_.add();
        return;
    }
    const std::optional<proto::FieldValue>
        next = stepped_choice(*cycle, arc_.views().arc, proto::FieldValue{tr.current}, dir);
    if (!next) {
        refusals_.add();
        return;
    }

    if (set_option_(index, *next, at) && cycle->relinks_nic)
        ask_relink_(*next, at);
    if (cycle->arms_reset)
        armed_ = true;
}

Transition HdTableState::open_browser_(proto::OptionRowIndex index, PageCall& at) {
    if (!at.ctx.launches.browser) {
        refusals_.add();
        return Transition{};
    }
    const app::OptionTable::Row& r = row_at(at.menu.options, index);
    pending_slot_ = file_row_slot(r);
    pending_file_ = infra::opt_ref_of(r.decl->file_arm());
    BrowserSession::Request req = file_row_browse(
        r,
        core_dir_,
        {file_stem_.view(), at.ctx.slot_starts, conf_gen_}
    );
    browsing_ = at.ctx.launches.browser->mint();
    req.ask = browsing_;
    return at.ctx.launches.browser->open(PageId::Browser, std::move(req));
}

void HdTableState::ask_mount_(proto::IoIndex slot, std::string_view path, PageCall& at) {
    const app::CoreScope scope{conf_gen_};
    const bool landed = path.empty()
        ? push_ask(at.ctx.ui_requests, app::UiRequest::UnmountImage{.index = slot, .scope = scope})
        : push_ask(
              at.ctx.ui_requests,
              app::UiRequest::MountImage{.index = slot, .scope = scope},
              path
          );
    if (!landed)
        refusals_.add();
}

void HdTableState::ask_reset_(proto::ResetEdge edge, PageCall& at) {
    if (!ask_core_reset(at.ctx.ui_requests, edge, conf_gen_))
        refusals_.add();
}

void HdTableState::ask_relink_(proto::FieldValue choice, PageCall& at) {
    if (!ask_nic_relink(at.ctx.ui_requests, choice, conf_gen_))
        refusals_.add();
}

Transition HdTableState::on_picked(const BrowserEntry& e, std::string_view path, PageCall& at) {
    TASTY_SEAT_BODY(HdTableState);
    if (path.empty()) {
        refusals_.add();
        return Transition::pop();
    }
    if (pending_file_) {
        if (pending_file_->recents
            && at.ctx.recents
            && !at.ctx.recents->update(
                file_stem_.view(),
                app::recents::RecentsStore::ListId::of(*pending_file_->recents),
                path,
                e.altname
            )) {
            refusals_.add();
        }
        remember_file_pick(
            {file_stem_.view(), at.ctx.slot_starts, conf_gen_},
            *pending_file_,
            path
        );
    }
    ask_mount_(pending_slot_, path, at);
    return Transition::pop();
}

Transition HdTableState::on_cancel(PageCall&) {
    TASTY_SEAT_BODY(HdTableState);
    return Transition::pop();
}

Transition HdTableState::on_eject(PageCall& at) {
    TASTY_SEAT_BODY(HdTableState);
    if (pending_file_) {
        remember_file_pick({file_stem_.view(), at.ctx.slot_starts, conf_gen_}, *pending_file_, {});
    }
    ask_mount_(pending_slot_, {}, at);
    return Transition::pop();
}

HdTableOptionsPlan::HdTableOptionsPlan(const HdPlanInputs& in)
    : title_(title_of(in)),
      table_(
          HdTableRows::Spec{
              .page = page_of(in),
              .env = in.env,
              .mt32_present = in.env.hdmask.intersects(kMt32Present)
          },
          in.at
      ),
      save_host_(HdCoreSaveSurface::Target::Config, kSaveHeading),
      any_(table_.row_count() != RowCount{}) {
    TASTY_SEAT_BODY(HdTableOptionsPlan);
}

PageId HdTableOptionsPlan::id() const {
    TASTY_SEAT_BODY(HdTableOptionsPlan);
    return PageId::HdTableSettings;
}

std::string_view HdTableOptionsPlan::title() const {
    TASTY_SEAT_BODY(HdTableOptionsPlan);
    return title_;
}

RowCount HdTableOptionsPlan::row_count() const {
    TASTY_SEAT_BODY(HdTableOptionsPlan);
    return table_.row_count() + kOneRow + kOneRow;
}

std::optional<HdTableOptionsPlan::Tail> HdTableOptionsPlan::tail_(RowIndex i) const noexcept {
    TASTY_SEAT_BODY(HdTableOptionsPlan);
    const RowIndex gap = row_after(table_.row_count());
    if (i == gap)
        return Tail::Gap;
    if (i == gap.next())
        return Tail::Save;
    return std::nullopt;
}

bool HdTableOptionsPlan::row_shown(RowIndex i, const PageView& at) const {
    TASTY_SEAT_BODY(HdTableOptionsPlan);
    if (tail_(i))
        return any_;
    return table_.row_shown(i, at);
}

std::optional<RowKey> HdTableOptionsPlan::row_key(RowIndex i) const {
    TASTY_SEAT_BODY(HdTableOptionsPlan);
    if (tail_(i) == Tail::Save)
        return save_row_.key();
    return table_.row_key(i);
}

app::hd::PageDescription::Row HdTableOptionsPlan::row_describe(
    RowIndex i,
    const PageView& at
) const {
    TASTY_SEAT_BODY(HdTableOptionsPlan);
    const std::optional<Tail> tail = tail_(i);
    if (!tail)
        return table_.row_describe(i, at);
    if (*tail == Tail::Gap)
        return gap_.describe(RowView{.at = at});
    PageView saving = at;
    saving.desk = infra::OptRef<const IOptionsSurface>{save_host_};
    return save_row_.describe(RowView{.at = saving});
}

Transition HdTableOptionsPlan::row_select(RowIndex i, PageCall& at) {
    TASTY_SEAT_BODY(HdTableOptionsPlan);
    const std::optional<Tail> tail = tail_(i);
    if (!tail)
        return table_.row_select(i, at);
    if (*tail == Tail::Gap)
        return Transition{};
    OptionsLend lend{save_host_};
    PageCall saving = at;
    saving.options = infra::OptRef<OptionsLend>{lend};
    return save_row_.select(RowCx{.at = saving});
}

Transition HdTableOptionsPlan::row_step(RowIndex i, CycleDir dir, PageCall& at) {
    TASTY_SEAT_BODY(HdTableOptionsPlan);
    if (tail_(i))
        return Transition{};
    return table_.row_step(i, dir, at);
}

std::optional<Transition> HdTableOptionsPlan::row_answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(HdTableOptionsPlan);
    return table_.row_answer(answer, at);
}

RowCount HdTableOptionsPlan::pinned() const noexcept {
    TASTY_SEAT_BODY(HdTableOptionsPlan);
    return kOneRow;
}

infra::Tally HdTableOptionsPlan::refusals() const noexcept {
    TASTY_SEAT_BODY(HdTableOptionsPlan);
    return table_.refusals().sum(save_host_.refusals());
}

std::optional<Transition> HdTableRows::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(HdTableRows);
    const auto browsed = answer.answering<BrowseAnswer>(state_.browsing_);
    if (!browsed)
        return std::nullopt;
    return deliver(*browsed, state_, at);
}

std::optional<Transition> HdTableOptionsPlan::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(HdTableOptionsPlan);
    return table_.answer(answer, at);
}

}
