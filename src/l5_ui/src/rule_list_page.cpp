// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/rule_list_page.h"

#include <utility>

#include "ui/advanced_doc.h"
#include "ui/controller_port.h"
#include "ui/draw_classic.h"
#include "ui/engine_core.h"
#include "ui/osd_renderer.h"
#include "ui/page_arg.h"
#include "ui/page_context.h"
#include "ui/page_row.h"
#include "ui/page_walk.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

constexpr std::string_view kTitle = "Advanced";
constexpr std::string_view kNew = " New                       \x16";
constexpr std::size_t kRuleColumns = 27;

}

RuleListPage::RuleListPage(Spec spec, PageCall& at)
    : spec_(std::move(spec)),
      buttons_(spec_.j_names) {
    TASTY_SEAT_BODY(RuleListPage);
    reload_(at);
}

PageId RuleListPage::id() const {
    TASTY_SEAT_BODY(RuleListPage);
    return PageId::AdvancedMapList;
}

PageFacts RuleListPage::facts() const {
    TASTY_SEAT_BODY(RuleListPage);
    PageFacts f{};
    f.wake_every_round = redraw_;
    return f;
}

infra::Tally RuleListPage::refusals() const noexcept {
    TASTY_SEAT_BODY(RuleListPage);
    return refusals_;
}

void RuleListPage::reload_(PageCall& at) {
    const app::input::DeviceRoster* roster = at.ctx.controllers ? at.ctx.controllers->roster()
                                                                : nullptr;
    const infra::OptRef<const app::input::RosterEntry> e = roster
        ? roster->find(spec_.device)
        : infra::OptRef<const app::input::RosterEntry>{};

    if (!e)
        return;
    numbering_ = svc::input::DeviceIndexMaps::of(e->key_bits, e->abs_bits);
    const AdvancedDoc doc = AdvancedDoc::load(*e, spec_.core, map_sources(at.ctx));
    rules_.clear();
    for (std::size_t n = 0; const std::optional<svc::AdvancedSlot> slot = svc::AdvancedSlot::at(n);
         ++n) {
        const svc::input::AdvancedRule rule = doc.rule(*slot);
        if (!rule.live())
            break;
        rules_.push_back(rule);
    }
    free_ = doc.first_free();
}

bool RuleListPage::full_() const noexcept {
    return rules_.size() >= svc::AdvancedSlot::kCount;
}

RowCount RuleListPage::lines_() const noexcept {
    return kOneRow + RowCount::truncating(rules_.size());
}

MenuMask RuleListPage::mask(const PageView&) const {
    TASTY_SEAT_BODY(RuleListPage);
    const MenuMask all = dense_mask(lines_());
    return full_() ? all.without(dense_mask(kOneRow)) : all;
}

RowIndex RuleListPage::selection() const {
    TASTY_SEAT_BODY(RuleListPage);
    return sel_;
}

void RuleListPage::set_selection(RowIndex row, PageCall&) {
    TASTY_SEAT_BODY(RuleListPage);
    sel_ = row;
    const RowCount height = osd_height();
    if (row <= kNewRow.next()) {
        first_line_ = RowIndex{};
    } else if (row < first_line_) {
        first_line_ = row;
    } else if (row >= first_line_ + height) {
        first_line_ = row_after(row.next().before() - height);
    }
}

void RuleListPage::on_facts(PageCall& at) {
    TASTY_SEAT_BODY(RuleListPage);
    redraw_ = std::exchange(stale_, false);
    if (redraw_)
        reload_(at);
}

Transition RuleListPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(RuleListPage);
    if (ev.buttons.intersects({UiEvent::Left | UiEvent::Back | UiEvent::Menu}))
        return Transition::pop();
    if (!ev.buttons.intersects({UiEvent::Select}))
        return Transition{};
    const std::optional<svc::AdvancedSlot> slot = sel_ == kNewRow
        ? free_
        : app::advanced_slot_after(sel_ - kNewRow.next());
    if (!slot) {
        refusals_.add();
        return Transition{};
    }

    stale_ = true;
    set_selection(kNewRow, at);
    return Transition::push(PageId::AdvancedMapEdit, PageArg{spec_.device, *slot});
}

std::string RuleListPage::text_at_(RowIndex line) const {
    if (line == kNewRow)
        return std::string{kNew};
    const RowSpan<const svc::input::AdvancedRule> rules{rules_};
    const infra::OptRef<const svc::input::AdvancedRule> rule = rules.find(
        row_after(line - kNewRow.next())
    );
    if (!rule)
        return {};
    std::string text = rule_line_text(*rule, buttons_, numbering_);
    if (text.size() < kRuleColumns)
        return text;
    text.resize(kRuleColumns);
    return text += '\x16';
}

bool RuleListPage::walk(PageWalk& out, const PageView&) const {
    TASTY_SEAT_BODY(RuleListPage);
    (void)out.page.title.assign(kTitle);
    out.title_arrow = OsdRenderer::kArrowNone;
    for (const RowIndex index : rows(kFullOsdRows)) {
        const proto::OsdRow row = osd_row_at(index.before());
        const RowIndex line = first_line_ + index.before();
        std::optional<Glyph> side;
        if (index == RowIndex{} && first_line_ != RowIndex{})
            side = Glyph::ArrowUp;
        if (row == last_osd_row(kFullOsdRows))
            side = Glyph::ArrowDown;
        PageRow r;
        r.classic = classic_row(
            row,
            text_at_(line),
            {.inverted = line == sel_ && lines_().contains(line),
             .stippled = line == kNewRow && full_(),
             .leftchar = side,
             .arrow = OsdRenderer::kArrowNone}
        );
        if (!out.push(r))
            break;
    }
    return true;
}

}
