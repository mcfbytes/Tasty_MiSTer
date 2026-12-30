// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/about_page.h"

#include <string>
#include <string_view>

#include "proto/item_table.h"
#include "ui/about_logo.h"
#include "ui/centre_in.h"
#include "ui/draw_classic.h"
#include "ui/osd_renderer.h"
#include "ui/page_context.h"
#include "ui/page_row.h"
#include "ui/page_walk.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

constexpr std::string_view kTitle = "About";
constexpr std::string_view kSiteText = "     www.MiSTerFPGA.org";
constexpr std::string_view kVersionText = "       MiSTer v";

constexpr std::string_view kNoName = "CORE";

constexpr std::string_view kCredits =
    "                                 "
    "MiSTer by Alexey Melnikov, based on MiST by Till Harbaum, Minimig by Dennis van Weeren and "
    "other projects. MiSTer hardware and software is distributed under the terms of the GNU "
    "General Public License version 3. MiSTer FPGA cores are the work of their respective authors "
    "under individual licensing. Go to www.MiSTerFPGA.org for more details.";

constexpr proto::OsdRow kSiteRow{10};
constexpr proto::OsdRow kVersionRow{12};
constexpr proto::OsdRow kCoreRow{13};
constexpr proto::OsdRow kCreditsRow{15};

std::string full_core_name(const proto::ItemTable& items) {
    std::string name{items.core_name()};
    if (name.empty())
        name = kNoName;
    for (const proto::Item& it : items.items()) {
        if (it.kind == proto::ItemKind::Version)
            name.append(" ").append(items.subfield(it, 1));
    }
    return name;
}

std::string centred(std::string_view text) {
    constexpr std::size_t kColumns = 30;
    const std::string_view shown = text.substr(0, kColumns);
    return std::string(CentreIn{kColumns}.before(shown.size()), ' ').append(shown);
}

}

AboutPage::AboutPage(const SystemFacts& facts, const proto::ItemTable& items)
    : version_(facts.version),
      core_(centred(full_core_name(items))) {
    TASTY_SEAT_BODY(AboutPage);
}

void AboutPage::on_enter(PageCall& at) {
    TASTY_SEAT_BODY(AboutPage);
    opened_ = now_(at.view());
    stars_.open(opened_);
    compose_backdrop_();
}

Transition AboutPage::on_tick(PageCall& at) {
    TASTY_SEAT_BODY(AboutPage);
    if (stars_.tick(now_(at.view())))
        compose_backdrop_();
    return Transition{};
}

void AboutPage::compose_backdrop_() noexcept {
    backdrop_.clear();
    proto::OsdRow row{};
    for (const AboutLogoRow& art : kAboutLogo) {
        backdrop_.draw(row, art);
        row += proto::kOneOsdRow;
    }
    stars_.plot(backdrop_);
}

std::string AboutPage::row_text_(proto::OsdRow row) const {
    if (row == kSiteRow)
        return std::string{kSiteText};
    if (row == kVersionRow)
        return std::string{kVersionText}.append(version_.view());
    if (row == kCoreRow)
        return core_;
    return {};
}

void AboutPage::on_facts(PageCall& at) {
    TASTY_SEAT_BODY(AboutPage);
    version_ = at.ctx.sys.version;
}

bool AboutPage::walk(PageWalk& out, const PageView& at) const {
    TASTY_SEAT_BODY(AboutPage);
    (void)out.page.title.assign(kTitle);
    out.title_arrow = OsdRenderer::kArrowNone;
    out.scrolled = scrolled_name(
        ScrollLine{.head = {}, .name = kCredits},
        kCreditsRow,
        now_(at) - opened_
    );
    out.backdrop = infra::OptRef<const OsdBackdrop>{backdrop_};
    for (const RowIndex r : rows(osd_height())) {
        const OsdRow line = osd_row_at(r.before());
        PageRow row;
        row.classic = classic_row(line, row_text_(line));
        if (!out.push(row))
            break;
    }
    return true;
}

Transition AboutPage::handle(const UiEvent& ev, PageCall&) {
    TASTY_SEAT_BODY(AboutPage);
    if (ev.buttons.intersects({UiEvent::Menu | UiEvent::Select | UiEvent::Left}))
        return Transition::pop();
    return Transition{};
}

os::RawMonotonicClock::time_point AboutPage::now_(const PageView& at) const noexcept {
    return at.ctx.clock ? at.ctx.clock->now() : os::RawMonotonicClock::time_point{};
}

}
