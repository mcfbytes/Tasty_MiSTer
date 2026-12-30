// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/unlock_page.h"

#include <cstddef>
#include <cstdint>
#include <string_view>

#include <linux/input-event-codes.h>

#include "app/hd/page_description.h"
#include "infra/opt_ref.h"
#include "os/clock.h"
#include "proto/types.h"
#include "ui/centre_in.h"
#include "ui/draw_classic.h"
#include "ui/key_decoder.h"
#include "ui/menu_lock.h"
#include "ui/osd_renderer.h"
#include "ui/page_context.h"
#include "ui/page_walk.h"
#include "ui/ui_event.h"

namespace mister::ui {
namespace {

constexpr RowCount kUnlockOsdRows{8};
constexpr std::string_view kTitle = "Locked";
constexpr std::string_view kPrompt = "      Enter unlock code";
constexpr RowIndex kPromptRow = RowIndex{} + RowCount{2};
constexpr RowIndex kDotsRow = RowIndex{} + RowCount{5};

constexpr proto::OsdColCount kDotSpan{29};
constexpr std::string_view kBlank = " ";
constexpr std::string_view kHdFilled = "* ";
constexpr std::string_view kHdEmpty = "- ";

}

PageId UnlockPage::id() const {
    TASTY_SEAT_BODY(UnlockPage);
    return PageId::Unlock;
}

PageFacts UnlockPage::facts() const {
    TASTY_SEAT_BODY(UnlockPage);
    PageFacts f{};
    f.osd_rows = kUnlockOsdRows;
    f.allows_global_hotkeys = false;
    return f;
}

MenuMask UnlockPage::mask(const PageView&) const {
    TASTY_SEAT_BODY(UnlockPage);
    return MenuMask{};
}

void UnlockPage::on_enter(PageCall&) {
    TASTY_SEAT_BODY(UnlockPage);
}

os::RawMonotonicClock::time_point UnlockPage::now(const PageView& at) const noexcept {
    return at.ctx.clock ? at.ctx.clock->now() : os::RawMonotonicClock::time_point{};
}

bool UnlockPage::walk(PageWalk& out, const PageView& at) const {
    TASTY_SEAT_BODY(UnlockPage);
    (void)out.page.title.assign(kTitle);
    out.page.shape = app::hd::PageDescription::Shape::List;
    out.title_arrow = OsdRenderer::kArrowNone;

    const LockStepCount total = at.menu.lock.length();
    const LockStepCount taken = at.menu.lock.progress();
    FixedStr<kClassicRowCap, StrFit::Clip> dots{};
    FixedStr<kClassicRowCap, StrFit::Clip> hd_dots{};
    const proto::OsdColCount margin = CentreIn{kDotSpan}.before(total.cells());
    for (proto::OsdCol col{}; margin.covers(col); col += proto::OsdColCount{1})
        (void)dots.append(kBlank);
    for (LockStepCount step{}; step < total; step += LockStepCount{1}) {
        const bool entered = step < taken;
        const char mark = glyph_char(entered ? Glyph::BarFilled : Glyph::BarEmpty);
        (void)dots.append(std::string_view{&mark, 1});
        (void)hd_dots.append(entered ? kHdFilled : kHdEmpty);
    }

    for (const RowIndex row : rows(kUnlockOsdRows)) {
        PageRow r;
        std::string_view text{};
        if (row == kPromptRow) {
            text = kPrompt;
            r.has_hd = true;
            r.hd.kind = app::hd::PageDescription::RowKind::Text;
            (void)r.hd.label.assign(kPrompt.substr(kPrompt.find_first_not_of(' ')));
        } else if (row == kDotsRow) {
            text = dots.view();
            r.has_hd = true;
            r.hd.kind = app::hd::PageDescription::RowKind::Text;
            (void)r.hd.label.assign(hd_dots.view());
        }
        r.classic = classic_row(osd_row_at(row.before()), text, {.arrow = OsdRenderer::kArrowNone});
        if (!out.push(r))
            break;
    }
    return true;
}

Transition UnlockPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(UnlockPage);
    if (at.menu.lock.feed(ev.buttons, now(at.view()))) {
        done_ = true;
        return Transition{};
    }
    if (ev.buttons.intersects({UiEvent::Menu}) && !ev.buttons.intersects({UiEvent::PadBack})) {
        return Transition::close_all();
    }
    return Transition{};
}

Transition UnlockPage::on_tick(PageCall& at) {
    TASTY_SEAT_BODY(UnlockPage);
    if (!done_)
        return Transition{};
    if (at.ctx.keys)
        at.ctx.keys->push_synth(proto::KeyCode{KEY_F12}.with_release());
    return Transition::pop();
}

std::unique_ptr<Page> make_unlock_page() {
    return std::make_unique<UnlockPage>();
}

}
