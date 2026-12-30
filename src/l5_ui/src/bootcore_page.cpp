// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/bootcore_page.h"

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "app/hd/page_description.h"
#include "infra/decimal_text.h"
#include "infra/percent.h"
#include "infra/prelude.h"
#include "proto/info_window.h"
#include "ui/bootcore_countdown.h"
#include "ui/osd_renderer.h"
#include "ui/page_context.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

constexpr std::string_view kKindPrefix = " Bootcore -> ";
constexpr std::string_view kNamePrefix = "  ";
constexpr std::string_view kCancelLine = "   Press any key to cancel";
constexpr std::string_view kLoadingLine = "           Loading...";

constexpr std::size_t kNameChars = 26;
constexpr std::string_view kLineBreak = "\n";

constexpr OsdRow kKindRow{1};
constexpr OsdRow kNameRow{2};
constexpr OsdRow kBarRow{3};
constexpr OsdRow kCancelRow{4};

constexpr unsigned kBarColumn = 1;
constexpr unsigned kBarCells = 25;
static_assert(kBarColumn + kBarCells == kCancelLine.size(), "the bar spans the cancel line");

constexpr std::string_view kStarting = "Starting ";
constexpr std::string_view kIn = " in ";
constexpr std::string_view kSecondsCancel = " s - press any button to cancel";
constexpr std::string_view kLoading = "Loading ";
constexpr std::string_view kHdTitle = "Start-up core";

using Message = FixedStr<256, StrFit::Clip>;

}

BootcorePage::BootcorePage(const PageView& at) noexcept
    : left_(at.menu.bootcore.offer().delay.length()) {
    (void)kind_line_.assign(kKindPrefix);
    (void)kind_line_.append(svc::bootcore_kind_word(at.menu.bootcore.offer().target));
    (void)name_line_.assign(kNamePrefix);
    (void)name_line_.append(name_(at).substr(0, kNameChars));
    Message m{};
    (void)m.assign(kind_line_.view());
    for (const std::string_view line : {name_line_.view(), std::string_view{}, kCancelLine}) {
        (void)m.append(kLineBreak);
        (void)m.append(line);
    }
    window_ = proto::info_window_for(m.view());
}

PageId BootcorePage::id() const {
    TASTY_SEAT_BODY(BootcorePage);
    return PageId::Info;
}

PageFacts BootcorePage::facts() const {
    TASTY_SEAT_BODY(BootcorePage);
    PageFacts f{};
    f.has_title_strip = false;
    f.keys = PageKeys::Below;
    f.wake_every_round = true;
    f.outlives_root = true;
    return f;
}

MenuMask BootcorePage::mask(const PageView&) const {
    TASTY_SEAT_BODY(BootcorePage);
    return MenuMask{};
}

bool BootcorePage::walk(PageWalk&, const PageView&) const {
    TASTY_SEAT_BODY(BootcorePage);
    return false;
}

std::optional<proto::InfoWindow> BootcorePage::info_window(const PageView&) const {
    TASTY_SEAT_BODY(BootcorePage);
    return window_;
}

Transition BootcorePage::on_tick(PageCall& at) {
    TASTY_SEAT_BODY(BootcorePage);
    if (!at.menu.bootcore.armed() && !at.menu.bootcore.loading())
        return Transition::pop();
    read_time_left_(at);
    return Transition{};
}

void BootcorePage::on_enter(PageCall& at) {
    TASTY_SEAT_BODY(BootcorePage);
    read_time_left_(at);
}

void BootcorePage::read_time_left_(PageCall& at) noexcept {
    if (at.ctx.clock)
        left_ = at.menu.bootcore.remaining(at.ctx.clock->now()).value_or(left_.zero());
}

std::string_view BootcorePage::name_(const PageView& at) const noexcept {
    return svc::bootcore_shown_name(at.menu.bootcore.offer().path.view());
}

void BootcorePage::render(OsdRenderer& out, const PageView& at) const {
    TASTY_SEAT_BODY(BootcorePage);
    const bool loading = at.menu.bootcore.loading();
    for (OsdRow row{}; window_.height.covers(row); row += proto::kOneOsdRow) {
        if (row == kKindRow) {
            out.text(row, loading ? std::string_view{} : kind_line_.view());
        } else if (row == kNameRow) {
            out.text(row, name_line_.view());
        } else if (row == kCancelRow) {
            out.text(row, loading ? kLoadingLine : kCancelLine, loading);
        } else {
            out.text(row, std::string_view{});
        }
    }
    if (!loading) {

        out.bar(kBarRow, kBarColumn, left_share_(at).part_of(kBarCells), kBarCells, kBarCells);
    }
}

bool BootcorePage::describe(app::hd::PageDescription& out, const PageView& at) const {
    TASTY_SEAT_BODY(BootcorePage);
    out = {};
    (void)out.title.assign(kHdTitle);
    app::hd::PageDescription::Row& banner = out.rows[0];
    banner.kind = app::hd::PageDescription::RowKind::Text;
    if (at.menu.bootcore.loading()) {
        (void)banner.label.assign(kLoading);
        (void)banner.label.append(name_(at));
    } else {
        (void)banner.label.assign(kStarting);
        (void)banner.label.append(name_(at));
        (void)banner.label.append(kIn);
        (void)banner.label.append(infra::DecimalText{left_.count()}.view());
        (void)banner.label.append(kSecondsCancel);
    }
    app::hd::PageDescription::Row& bar = out.rows[1];
    bar.kind = app::hd::PageDescription::RowKind::Bar;
    if (!at.menu.bootcore.loading())
        bar.fill = left_share_(at);
    constexpr std::uint8_t kDescribedRows = 2;
    out.row_count = RowCount::truncating(kDescribedRows);
    out.total = RowCount::truncating(kDescribedRows);
    return true;
}

Transition BootcorePage::handle(const UiEvent& ev, PageCall&) {
    TASTY_SEAT_BODY(BootcorePage);
    if (ev.buttons.without({UiEvent::Find}) != UiButtonMask{})
        return Transition::pop();
    return Transition{};
}

infra::Percent BootcorePage::left_share_(const PageView& at) const noexcept {
    return infra::Percent::share(
        infra::Percent::Spans{.part = left_, .whole = at.menu.bootcore.offer().delay.length()}
    );
}

std::unique_ptr<Page> make_bootcore_page(const PageView& at) {
    return std::make_unique<BootcorePage>(at);
}

}
