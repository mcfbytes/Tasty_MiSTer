// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/core_settings_page.h"

#include <algorithm>
#include <array>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

#include "app/picture_place_desk.h"
#include "cores/drive_act.h"
#include "infra/indexed_array.h"
#include "infra/message_sum.h"
#include "ui/arc_label.h"
#include "ui/browser_launch.h"
#include "ui/build_env.h"
#include "ui/config_slots_page.h"
#include "ui/draw_classic.h"
#include "ui/osd_renderer.h"
#include "ui/page_ask.h"
#include "ui/slot_labels.h"
#include "ui/synth_reading.h"
#include "ui/options_keys.h"
#include "ui/page_context.h"
#include "ui/page_home.h"
#include "ui/resolved_labels.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

constexpr const char kStdExit[] = "            exit";
constexpr const char kStdBack[] = "            back";

constexpr std::string_view kNameIndent = "   ";

struct LinkTarget {
    cores::OptionRow::Link kind;
    PageId page;

    std::optional<PageArg> fixed_arg;
    std::string_view evidence;
};

constexpr auto kLinkTargets = std::to_array<LinkTarget>({
    {cores::OptionRow::Link::None,
     PageId::None,
     PageArg{},
     "no factory in this tree: refused and counted"},
    {cores::OptionRow::Link::SubPage,
     PageId::CoreSettings,
     std::nullopt,
     "menu.cpp:4970-4985 — another page of this same table"},
    {cores::OptionRow::Link::LoadConfig,
     PageId::ConfigSlots,
     PageArg{ConfigSlotsMode::Load},
     "menu.cpp:4987-4999"},
    {cores::OptionRow::Link::SaveConfig,
     PageId::ConfigSlots,
     PageArg{ConfigSlotsMode::Save},
     "menu.cpp:5001-5013"},
    {cores::OptionRow::Link::Mt32Pi,
     PageId::CoreSettings,
     std::nullopt,
     "menu.cpp:4773, :6052 — the page of this table that holds the synth's rows"},
});

static_assert(
    infra::rows_are_ordinal(kLinkTargets),
    "every Link names its target; a row without one would refuse silently"
);

constexpr bool buildable(PageId page) noexcept {
    const PageHome& home = kPageHome[infra::ordinal(page)];
    return home.builder != PageBuilder::None && home.tree != OsdTree::Hd;
}

constexpr infra::OptRef<const LinkTarget> link_target_of(cores::OptionRow::Link link) {
    for (const LinkTarget& t : kLinkTargets) {
        if (t.kind == link)
            return infra::OptRef<const LinkTarget>{t};
    }
    return {};
}

constexpr bool names_alone(const cores::OptionRow& d) noexcept {
    const cores::OptionRow::FileArm* file = d.file_arm();
    return file != nullptr && file->name_alone;
}

constexpr std::string_view kCurrentConfig = "Current Config";

constexpr bool reads_synth(const cores::OptionRow& d) noexcept {
    const cores::OptionRow::SeparatorArm* line = d.separator_arm();
    return line != nullptr && line->reads_synth;
}

constexpr std::size_t file_row_columns(const cores::OptionRow& d) noexcept {
    const cores::OptionRow::FileArm* file = d.file_arm();
    return file != nullptr && file->counted ? kStripedRowColumns : kClassicRowColumns;
}

inline constexpr std::size_t kHostOffSlot = 0;
inline constexpr std::size_t kHostOnSlot = 1;

app::hd::PageDescription::RowKind row_kind_of(cores::OptionRow::Kind k) noexcept {
    switch (k) {
        case cores::OptionRow::Kind::Separator:
            return app::hd::PageDescription::RowKind::Separator;
        case cores::OptionRow::Kind::Link:
            return app::hd::PageDescription::RowKind::Submenu;
        case cores::OptionRow::Kind::Cycle:
            return app::hd::PageDescription::RowKind::Value;
        case cores::OptionRow::Kind::Action:
        case cores::OptionRow::Kind::File:
        case cores::OptionRow::Kind::Host:
        case cores::OptionRow::Kind::kCount:
            break;
    }
    return app::hd::PageDescription::RowKind::Action;
}

}

CoreSettingsPage::CoreSettingsPage(Spec s, PageCall& at)
    : page_(s.page),
      title_(std::move(s.title)),
      osd_mask_(s.osd_mask),
      arc_{s.custom_aspect_ratio},
      conf_gen_(s.conf_gen),
      file_stem_(s.file_stem) {
    media_.follow(s.host, s.conf_gen, s.file_stem);
    walk_rows_(at);
    menu_returns_ = opened_by_returning_link(at.view());
}

std::string CoreSettingsPage::value_label(
    const cores::OptionRow::CycleArm& d,
    proto::FieldValue slot
) const {
    return resolve_arc(d.value_name(slot), arc_.views().arc);
}

std::string CoreSettingsPage::cycle_value(const app::OptionTable::Row& r) const {
    const cores::OptionRow::CycleArm* d = r.decl->cycle_arm();
    if (d == nullptr)
        return {};
    const std::string resolved = resolve_arc(r.text.view(), arc_.views().arc);
    return resolved.empty() ? value_label(*d, drawn_choice(r)) : resolved;
}

proto::FieldValue CoreSettingsPage::drawn_choice(const app::OptionTable::Row& r) const {
    const cores::OptionRow::CycleArm* d = r.decl->cycle_arm();
    if (d == nullptr)
        return {};
    const proto::FieldCount choices = d->choice_count();
    if (choices == proto::FieldCount{})
        return {};

    return choice_slot(ResolvedLabels{*d, arc_.views().arc}, proto::FieldValue{r.current}, choices);
}

void CoreSettingsPage::walk_rows_(PageCall& at) {
    lines_.clear();
    selectable_ = RowCount{};
    for (std::uint8_t i = 0; i < at.menu.options.count; ++i) {
        const proto::OptionRowIndex row_no{i};
        const app::OptionTable::Row& row = row_at(at.menu.options, row_no);
        if (!row.decl || row.decl->page != page_)
            continue;

        const cores::OptionRow::LinkArm* link = row.decl->link_arm();
        if (link != nullptr) {
            const infra::OptRef<const LinkTarget> target = link_target_of(link->link);
            if (!target || !buildable(target->page))
                continue;
            if (link->link == cores::OptionRow::Link::Mt32Pi && !osd_mask_.intersects(kMt32Present))
                continue;
        }
        Line l;
        l.index = row_no;
        l.selectable = row.decl->kind() != cores::OptionRow::Kind::Separator;
        if (l.selectable) {
            l.ordinal = row_after(selectable_);
            selectable_ += kOneRow;
        }
        lines_.push_back(l);
    }
}

RowIndex CoreSettingsPage::ordinal_from_(proto::OptionRowIndex index) const noexcept {
    for (const Line& l : lines_)
        if (l.selectable && l.index >= index)
            return l.ordinal;
    return exit_ordinal();
}

void CoreSettingsPage::rebuild(const proto::ItemTable&, const BuildEnv& env, PageCall& at) {
    TASTY_SEAT_BODY(CoreSettingsPage);
    std::optional<proto::OptionRowIndex> held{};
    if (const infra::OptRef<const Line> line = line_for_ordinal(sel_))
        held = line->index;
    osd_mask_ = env.hdmask;
    walk_rows_(at);
    sel_ = held ? ordinal_from_(*held) : exit_ordinal();
    track_viewport();
}

bool CoreSettingsPage::opened_by_returning_link(const PageView& at) const noexcept {
    const auto opens_this = [this](const app::OptionTable::Row& row) {
        const cores::OptionRow::LinkArm* link = row.decl ? row.decl->link_arm() : nullptr;
        return link != nullptr && link->menu_returns && link->link_page == page_;
    };
    return std::ranges::any_of(
        std::span(at.menu.options.rows).first(at.menu.options.count),
        opens_this
    );
}

RowIndex CoreSettingsPage::exit_drawn() const noexcept {
    const RowCount rows = osd_height();
    const RowCount content = RowCount::truncating(lines_.size());

    return (content + kOneRow <= rows) ? row_after(rows - kOneRow) : row_after(content);
}

std::optional<RowIndex> CoreSettingsPage::line_position_(RowIndex o) const noexcept {
    const RowSpan<const Line> lines{lines_};
    for (const RowIndex r : rows(lines.size())) {
        if (lines[r].selectable && lines[r].ordinal == o)
            return r;
    }
    return std::nullopt;
}

infra::OptRef<const CoreSettingsPage::Line> CoreSettingsPage::line_for_ordinal(
    RowIndex o
) const noexcept {
    const std::optional<RowIndex> position = line_position_(o);
    if (!position)
        return {};
    return RowSpan<const Line>{lines_}.find(*position);
}

void CoreSettingsPage::on_enter(PageCall& at) {
    TASTY_SEAT_BODY(CoreSettingsPage);
    media_.enter(at);
    core_dir_.assign(at.ctx.session.core_dir.view());
}

void CoreSettingsPage::ask_mount(proto::IoIndex index, std::string_view path, PageCall& at) {
    const app::CoreScope scope{conf_gen_};
    const bool landed = path.empty()
        ? push_ask(at.ctx.ui_requests, app::UiRequest::UnmountImage{.index = index, .scope = scope})
        : push_ask(
              at.ctx.ui_requests,
              app::UiRequest::MountImage{.index = index, .scope = scope},
              path
          );
    if (!landed)
        refusals_.add();
}

template <class A>
bool CoreSettingsPage::push_op(const A& op, PageCall& at) {
    TASTY_SEAT_BODY(CoreSettingsPage);
    if (!at.ctx.link_tx || !at.ctx.link_tx->push(op)) {
        refusals_.add();
        return false;
    }
    return true;
}

MenuMask CoreSettingsPage::mask(const PageView& at) const {
    TASTY_SEAT_BODY(CoreSettingsPage);
    MenuMask m = dense_mask(selectable_ + kOneRow);
    for (const Line& l : lines_)
        if (l.selectable && row_at(at.menu.options, l.index).skipped)
            m = m.without(l.ordinal);
    return m;
}

bool CoreSettingsPage::host_on(const app::OptionTable::Row& r, const PageView& at) const noexcept {
    const cores::OptionRow::HostArm* host = r.decl->host_arm();
    if (host == nullptr)
        return false;
    switch (host->host) {
        case cores::OptionRow::Host::JoySwap:
            return r.current != 0;
        case cores::OptionRow::Host::PicturePlace:
            return at.ctx.picture && at.ctx.picture->adjusting();
        case cores::OptionRow::Host::None:
        case cores::OptionRow::Host::kCount:
            break;
    }
    return false;
}

std::string CoreSettingsPage::compose(const Line& l, const PageView& at) const {
    const auto& tr = row_at(at.menu.options, l.index);
    const cores::OptionRow& d = *tr.decl;
    std::string s;
    switch (d.kind()) {
        case cores::OptionRow::Kind::Separator:
            s.assign(d.label);
            if (reads_synth(d)) {
                s.assign(1, ' ').append(kCurrentConfig).append(": ");
                s.append(synth_reading(osd_mask_));
            }
            return s;
        case cores::OptionRow::Kind::kCount:
            return s;
        case cores::OptionRow::Kind::Action:
            s.assign(d.label);
            return s;
        case cores::OptionRow::Kind::Link:
            s.assign(d.label);
            s.resize(kArrowColumn, ' ');
            s.push_back(glyph_char(Glyph::SubmenuArrow));
            return s;
        case cores::OptionRow::Kind::Host: {
            s.assign(d.label);

            const cores::OptionRow::HostArm* host = d.host_arm();
            if (host != nullptr && host->values.size() > kHostOnSlot) {
                s.append(host->values[host_on(tr, at) ? kHostOnSlot : kHostOffSlot]);
            }
            return s;
        }
        case cores::OptionRow::Kind::Cycle: {
            s.assign(d.label);
            s.append(cycle_value(tr));
            return s;
        }
        case cores::OptionRow::Kind::File:
            if (!tr.bare)
                s.assign(names_alone(d) ? kNameIndent : d.label);
            s.append(tr.text.view());
            if (s.size() > file_row_columns(d))
                s.resize(file_row_columns(d));
            return s;
    }
    return s;
}

std::string CoreSettingsPage::row_text(RowIndex row, const PageView& at) const {
    TASTY_SEAT_BODY(CoreSettingsPage);
    if (const infra::OptRef<const Line> line = RowSpan<const Line>{lines_}.find(row)) {
        return compose(*line, at);
    }
    if (row == exit_drawn())
        return page_ == proto::kRootSubmenu ? kStdExit : kStdBack;
    return {};
}

template <class Visit>
void CoreSettingsPage::for_each_row(Visit&& visit, const PageView& at) const {
    const RowIndex exit_row = exit_drawn();
    const RowCount content = RowCount::truncating(lines_.size());
    const RowIndex last = std::max(row_after(content), exit_row + kOneRow);
    const RowSpan<const Line> lines{lines_};
    for (RowIndex drawn{}; drawn < last; drawn += kOneRow) {
        infra::OptRef<const Line> line{};
        if (drawn < row_after(content))
            line = infra::OptRef<const Line>{lines[drawn]};
        bool selected = false;
        bool stippled = false;
        if (line) {
            selected = line->selectable && sel_ == line->ordinal;
            stippled = row_at(at.menu.options, line->index).dimmed;
        } else if (drawn == exit_row) {
            selected = sel_ == exit_ordinal();
        }
        const std::string text = row_text(drawn, at);
        visit(drawn, line, std::string_view{text}, selected, stippled);
    }
}

app::hd::PageDescription::Row CoreSettingsPage::hd_row(
    infra::OptRef<const Line> line,
    std::string_view text,
    bool stippled,
    const PageView& at
) const {
    app::hd::PageDescription::Row row;
    row.enabled = !stippled;
    if (!line) {
        row.kind = app::hd::PageDescription::RowKind::Action;
        (void)row.label.assign(plain_label(text));
        return row;
    }
    const app::OptionTable::Row& tr = row_at(at.menu.options, line->index);
    const cores::OptionRow& d = *tr.decl;
    row.kind = row_kind_of(d.kind());
    (void)row.label.assign(plain_label(d.label));
    if (d.kind() == cores::OptionRow::Kind::Cycle) {
        row.steps = true;
        (void)row.value.assign(cycle_value(tr));
    } else if (reads_synth(d)) {
        row.kind = app::hd::PageDescription::RowKind::ReadOut;
        (void)row.label.assign(kCurrentConfig);
        (void)row.value.assign(synth_reading(osd_mask_));
    } else if (d.kind() == cores::OptionRow::Kind::Separator && !d.label.empty()) {
        row.kind = app::hd::PageDescription::RowKind::Header;
    }
    return row;
}

std::optional<Glyph> CoreSettingsPage::leftchar_of(OsdRow row, bool ring) const noexcept {
    const RowCount rows = osd_height();
    if (rows.empty() || exit_drawn() < row_after(rows))
        return std::nullopt;
    if (row == proto::OsdRow{} && first_row_ != RowIndex{})
        return Glyph::ArrowUp;
    if (row == last_osd_row(rows) && !ring)
        return Glyph::ArrowDown;
    return std::nullopt;
}

bool CoreSettingsPage::walk(PageWalk& out, const PageView& at) const {
    TASTY_SEAT_BODY(CoreSettingsPage);
    (void)out.page.title.assign(title_);
    out.title_arrow = OsdRenderer::kArrowNone;

    const RowCount rows = osd_height();
    if (rows.empty())
        return false;
    const bool at_root = page_ == proto::kRootSubmenu;
    const RowIndex exit_row = exit_drawn();

    struct Drawn {
        RowIndex drawn;
        infra::OptRef<const Line> line;
        std::string text;
        bool selected;
        bool stippled;
        bool in_window = false;
    };

    std::vector<Drawn> drawn_rows;
    for_each_row(
        [&](RowIndex drawn,
            infra::OptRef<const Line> line,
            std::string_view text,
            bool selected,
            bool stippled) {
            drawn_rows.push_back(Drawn{drawn, line, std::string{text}, selected, stippled});
        },
        at
    );

    const auto is_hd = [&](const Drawn& d) {
        return d.line.has_value() || d.drawn == exit_row;
    };
    RowCount total{};
    RowIndex selected{};
    for (const Drawn& d : drawn_rows) {
        if (!is_hd(d))
            continue;
        if (d.selected)
            selected = row_after(total);
        total += kOneRow;
    }
    const app::hd::HdWindow win = out.window(selected, total);

    const RowRange window = ui::rows(win.start, win.len);
    RowIndex row_no{};
    for (std::size_t i = 0; i < drawn_rows.size(); ++i) {
        const Drawn& d = drawn_rows[i];
        if (!is_hd(d))
            continue;
        const RowIndex index = row_no;
        row_no += kOneRow;
        if (!window.contains(index))
            continue;
        drawn_rows[i].in_window = true;
        PageRow r;
        r.has_hd = true;
        r.hd = hd_row(d.line, d.text, d.stippled, at);
        r.hd.selected = d.selected;
        if (d.drawn >= first_row_ && d.drawn - first_row_ < rows) {
            const OsdRow row = osd_row_at(d.drawn - first_row_);

            const bool ring = at_root && d.drawn == exit_row;
            r.classic = classic_row(
                row,
                d.text,
                {.inverted = d.selected,
                 .stippled = d.stippled,
                 .leftchar = leftchar_of(row, ring),
                 .arrow = ring ? (OsdRenderer::kArrowLeft | OsdRenderer::kArrowRight)
                               : OsdRenderer::kArrowNone}
            );
        }
        if (!out.push(r))
            break;
    }

    for (RowCount r{}; r < rows; r += kOneRow) {
        const infra::OptRef<const Drawn> found = RowSpan<const Drawn>{drawn_rows}.find(
            first_row_ + r
        );
        if (found && found->in_window)
            continue;

        const bool ring = at_root && found && found->drawn == exit_row;
        const OsdRow row = osd_row_at(r);
        PageRow pr;
        pr.has_hd = false;
        pr.classic = classic_row(
            row,
            found ? found->text : std::string{},
            {.inverted = found && found->selected,
             .stippled = found && found->stippled,
             .leftchar = leftchar_of(row, ring),
             .arrow = ring ? (OsdRenderer::kArrowLeft | OsdRenderer::kArrowRight)
                           : OsdRenderer::kArrowNone}
        );
        if (!out.push(pr))
            break;
    }
    return true;
}

void CoreSettingsPage::track_viewport() noexcept {
    TASTY_SEAT_BODY(CoreSettingsPage);
    const RowCount rows = osd_height();
    if (rows.empty())
        return;
    const RowIndex exit_row = exit_drawn();
    if (exit_row < row_after(rows)) {
        first_row_ = RowIndex{};
        return;
    }

    if (sel_ == RowIndex{})
        first_row_ = RowIndex{};
    RowIndex drawn = exit_row;
    if (sel_ != exit_ordinal()) {
        const std::optional<RowIndex> position = line_position_(sel_);
        if (!position)
            return;
        drawn = *position;
    }
    if (drawn < first_row_) {
        first_row_ = drawn;
    } else if (drawn >= first_row_ + rows) {
        first_row_ = drawn - rows + kOneRow;
    }
}

Transition CoreSettingsPage::leave(PageCall& at) {
    TASTY_SEAT_BODY(CoreSettingsPage);
    if (armed_) {
        ask_reset(proto::ResetEdge::option_settle(), at);
        armed_ = false;
    }
    return Transition::pop();
}

void CoreSettingsPage::step_file(
    const Line& l,
    const cores::OptionRow::FileArm& file,
    bool minus,
    PageCall& at
) {
    if (file.counted) {
        ask_drives(l, minus ? cores::DriveAct::Remove : cores::DriveAct::Add, at);
    } else if (file.minus_clears && minus) {
        ask_mount(file.slot, {}, at);
    } else {
        refusals_.add();
    }
}

void CoreSettingsPage::ask_drives(const Line& l, cores::DriveAct act, PageCall& at) {
    (void)
        push_op(proto::LinkOp::SetCoreOption{.row = l.index, .choice = cores::choice_of(act)}, at);
}

void CoreSettingsPage::eject_counted_drives(PageCall& at) {
    for (const Line& l : lines_) {
        const cores::OptionRow::FileArm* file = row_at(at.menu.options, l.index).decl->file_arm();
        if (file == nullptr || !file->counted)
            continue;
        ask_drives(l, cores::DriveAct::EjectAll, at);
        return;
    }
}

void CoreSettingsPage::select_next_drive(PageCall& at) {
    const infra::OptRef<const Line> next = line_for_ordinal(sel_ + kOneRow);
    if (!next || row_at(at.menu.options, next->index).skipped)
        return;
    const cores::OptionRow::FileArm* file = row_at(at.menu.options, next->index).decl->file_arm();
    if (file != nullptr && file->counted)
        set_selection(next->ordinal, at);
}

void CoreSettingsPage::ask_reset(proto::ResetEdge edge, PageCall& at) {
    if (!ask_core_reset(at.ctx.ui_requests, edge, conf_gen_))
        refusals_.add();
}

void CoreSettingsPage::ask_relink(proto::FieldValue choice, PageCall& at) {
    if (!ask_nic_relink(at.ctx.ui_requests, choice, conf_gen_))
        refusals_.add();
}

BrowserSession::Request CoreSettingsPage::browser_request(
    const app::OptionTable::Row& r,
    PageCall& at
) {
    pending_slot_ = file_row_slot(r);
    pending_file_ = infra::opt_ref_of(r.decl->file_arm());
    return file_row_browse(r, core_dir_, {file_stem_.view(), at.ctx.slot_starts, conf_gen_});
}

std::string CoreSettingsPage::start_for_(const cores::OptionRow::FileArm& file, PageCall& at) {
    using Start = cores::OptionRow::BrowseStart;
    if (file.start == Start::Home)
        return {};
    if (file.start == Start::Held)
        return media_.path(file.slot, at.view());
    const proto::IoIndex slot = file.starts_with.value_or(file.slot);
    const proto::FileRowId key = proto::FileRowId::mount(slot);
    if (at.ctx.slot_starts) {
        const std::string_view last = at.ctx.slot_starts->get(conf_gen_, key);
        if (!last.empty())
            return std::string{last};
    }
    const std::string held = media_.path(slot, at.view());
    if (at.ctx.slot_starts && !held.empty())
        at.ctx.slot_starts->set(conf_gen_, key, held);
    return held;
}

Transition CoreSettingsPage::open_browser(
    const app::OptionTable::Row& r,
    bool recents_first,
    PageCall& at
) {
    TASTY_SEAT_BODY(CoreSettingsPage);
    if (!at.ctx.launches.browser) {
        refusals_.add();
        return Transition{};
    }
    BrowserSession::Request req = browser_request(r, at);
    if (recents_first) {

        if (!at.ctx.recents) {
            refusals_.add();
            return Transition{};
        }
        if (!req.recents || at.ctx.recents->load(req.recents_core, *req.recents).empty()) {
            return Transition{};
        }
        req.recents_first = true;
    } else if (pending_file_) {
        req.start_path = start_for_(*pending_file_, at);
    }
    browsing_ = at.ctx.launches.browser->mint();
    req.ask = browsing_;
    return at.ctx.launches.browser->open(PageId::Browser, std::move(req));
}

Transition CoreSettingsPage::act_on_host(const Line& l, const OptionsKeys& keys, PageCall& at) {
    const app::OptionTable::Row& tr = row_at(at.menu.options, l.index);
    const cores::OptionRow::HostArm* host = tr.decl->host_arm();
    if (host == nullptr)
        return Transition{};
    switch (host->host) {
        case cores::OptionRow::Host::JoySwap:

            if (!keys.select && !(host->steps && (keys.plus || keys.minus)))
                return Transition{};
            if (tr.dimmed)
                break;
            (void)push_op(
                proto::LinkOp::SetCoreOption{
                    .row = l.index,
                    .choice = proto::FieldValue::flag(!host_on(tr, at.view()))
                },
                at
            );
            return Transition{};
        case cores::OptionRow::Host::PicturePlace:

            if (!keys.select)
                return Transition{};
            if (!at.ctx.picture || !at.ctx.picture->toggle())
                break;
            return Transition::close_all();
        case cores::OptionRow::Host::None:
        case cores::OptionRow::Host::kCount:
            break;
    }
    refusals_.add();
    return Transition{};
}

Transition CoreSettingsPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(CoreSettingsPage);
    const bool at_root = page_ == proto::kRootSubmenu;
    const OptionsKeys keys = OptionsKeys::of(ev);

    if (keys.menu && (at_root || !keys.pad_back))
        return menu_returns_ ? leave(at) : Transition::close_all();

    if (!at_root && (keys.back || keys.pad_back || keys.left))
        return leave(at);
    if (at_root && keys.no_row_key()) {
        if (keys.back) {
            eject_counted_drives(at);
            return Transition{};
        }

        if (const std::optional<Transition> ring = ring_transition(at_root, keys))
            return *ring;
        return Transition{};
    }
    if (keys.no_row_key())
        return Transition{};
    const bool select = keys.select;
    const bool minus = keys.minus;
    const bool recent = keys.recent;

    if (sel_ == exit_ordinal()) {
        if (!select)
            return Transition{};
        return at_root ? Transition::leave() : leave(at);
    }
    const infra::OptRef<const Line> l = line_for_ordinal(sel_);
    if (!l || !row_at(at.menu.options, l->index).decl) {
        refusals_.add();
        return Transition{};
    }
    const app::OptionTable::Row& tr = row_at(at.menu.options, l->index);
    const cores::OptionRow& d = *tr.decl;

    switch (d.kind()) {
        case cores::OptionRow::Kind::File: {
            const cores::OptionRow::FileArm* file = d.file_arm();
            if (file == nullptr)
                break;

            if (!select && !recent) {
                step_file(*l, *file, minus, at);
                return Transition{};
            }

            if (tr.skipped || (file->counted && tr.bare) || (tr.dimmed && !file->counted)) {
                refusals_.add();
                return Transition{};
            }

            if (!select && file->recents_in_browser_only)
                return Transition{};
            if (file->ejects_on_select && tr.current != 0) {
                ask_mount(file->slot, {}, at);
                return Transition{};
            }
            return open_browser(tr, !select && recent, at);
        }
        case cores::OptionRow::Kind::Cycle: {
            const cores::OptionRow::CycleArm* cycle = d.cycle_arm();
            if (cycle == nullptr)
                break;

            if (!select && !keys.plus && !minus && !cycle->steps_on_recent)
                return Transition{};

            const std::optional<proto::FieldValue> next = stepped_choice(
                *cycle,
                arc_.views().arc,
                proto::FieldValue{tr.current},
                minus ? CycleDir::Back : CycleDir::Next
            );
            if (!next) {
                refusals_.add();
                return Transition{};
            }
            const bool landed = push_op(
                proto::LinkOp::SetCoreOption{.row = l->index, .choice = *next},
                at
            );

            if (landed && cycle->relinks_nic)
                ask_relink(*next, at);
            if (cycle->arms_reset)
                armed_ = true;
            return Transition{};
        }
        case cores::OptionRow::Kind::Action: {
            if (!select)
                return Transition{};
            const cores::OptionRow::ActionArm* action = d.action_arm();
            if (action != nullptr && action->core_act) {
                (void)push_op(
                    proto::LinkOp::SetCoreOption{.row = l->index, .choice = proto::FieldValue{}},
                    at
                );
                if (action->arms_reset)
                    armed_ = true;
                return Transition{};
            }
            if (action == nullptr || action->reset_act == cores::OptionRow::ResetAct::None) {
                refusals_.add();
                return Transition{};
            }

            ask_reset(
                proto::ResetEdge::option_action(
                    action->reset_act == cores::OptionRow::ResetAct::Cold
                ),
                at
            );
            return Transition::close_all();
        }
        case cores::OptionRow::Kind::Link: {
            if (!select)
                return Transition{};
            const cores::OptionRow::LinkArm* link = d.link_arm();

            const infra::OptRef<const LinkTarget> found = link != nullptr
                ? link_target_of(link->link)
                : infra::OptRef<const LinkTarget>{};
            if (!found || !buildable(found->page) || link == nullptr) {
                refusals_.add();
                return Transition{};
            }
            const LinkTarget& target = *found;
            const PageArg arg = target.fixed_arg.value_or(PageArg{link->link_page});
            return Transition::push(target.page, arg);
        }
        case cores::OptionRow::Kind::Host:
            return act_on_host(*l, keys, at);
        case cores::OptionRow::Kind::Separator:
        case cores::OptionRow::Kind::kCount:
            break;
    }
    refusals_.add();
    return Transition{};
}

Transition CoreSettingsPage::on_picked(const BrowserEntry& e, std::string_view path, PageCall& at) {
    TASTY_SEAT_BODY(CoreSettingsPage);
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
    ask_mount(pending_slot_, path, at);
    const infra::OptRef<const Line> picked = line_for_ordinal(sel_);
    const cores::OptionRow::FileArm* file = picked
        ? row_at(at.menu.options, picked->index).decl->file_arm()
        : nullptr;
    if (file != nullptr && file->closes_on_pick)
        return Transition::close_all();
    if (file != nullptr && file->counted)
        select_next_drive(at);
    return Transition::pop();
}

Transition CoreSettingsPage::on_cancel(PageCall&) {
    TASTY_SEAT_BODY(CoreSettingsPage);
    return Transition::pop();
}

Transition CoreSettingsPage::on_eject(PageCall& at) {
    TASTY_SEAT_BODY(CoreSettingsPage);

    if (pending_file_ && !pending_file_->starts_with) {
        remember_file_pick({file_stem_.view(), at.ctx.slot_starts, conf_gen_}, *pending_file_, {});
    }
    ask_mount(pending_slot_, {}, at);
    return Transition::pop();
}

std::optional<Transition> CoreSettingsPage::on_answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(CoreSettingsPage);
    const auto browsed = answer.answering<BrowseAnswer>(browsing_);
    if (!browsed)
        return std::nullopt;
    return deliver(*browsed, *this, at);
}

}
