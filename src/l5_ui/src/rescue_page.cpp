// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/rescue_page.h"

#include <array>
#include <cstddef>
#include <string_view>

#include "app/ui_request.h"
#include "app/ui_request_ring.h"
#include "infra/message_sum.h"
#include "infra/opt_ref.h"
#include "os/clock.h"
#include "svc/config/ini_edit.h"
#include "svc/config/ini_scope.h"
#include "svc/config/setting_edit.h"
#include "svc/config/setting_id.h"
#include "svc/config/setting_number.h"
#include "svc/config/setting_value.h"
#include "ui/draw_classic.h"
#include "ui/osd_renderer.h"
#include "ui/page_arg.h"
#include "ui/page_ask.h"
#include "ui/page_context.h"
#include "ui/pair_start.h"
#include "ui/settings/rescue_session.h"
#include "ui/settings/settings_port.h"
#include "ui/system_facts.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

using Row = RescuePage::Row;

struct RowSpec {
    Row row;
    std::string_view label;
};

constexpr auto kRows = std::to_array<RowSpec>({
    {Row::Keep, " Keep this safe picture"},
    {Row::RestorePrevious, " Restore previous settings"},
    {Row::GoBack, " Go back to my settings"},
    {Row::SettingsProfile, " Settings profile"},
    {Row::PairBluetooth, " Pair Bluetooth controller"},
    {Row::HdMenuOff, " Turn the HD menu off"},
    {Row::Reboot, " Reboot"},
});
static_assert(kRows.size() == infra::ordinal(Row::kCount), "one spec per Rescue row");

constexpr bool rows_in_order() noexcept {
    for (std::size_t i = 0; i < kRows.size(); ++i) {
        if (infra::ordinal(kRows[i].row) != i)
            return false;
    }
    return true;
}

static_assert(rows_in_order(), "kRows is indexed by the Row value");

constexpr std::string_view kTitle = "Rescue";
constexpr std::string_view kHint = " Hold Menu 6 s: next analog set";

constexpr proto::OsdRow kVerdictRow{2};
constexpr proto::OsdRow kHintRow{3};
constexpr RowCount kFirstActRow{5};

[[nodiscard]] RowIndex index_of(Row row) noexcept {
    return RowIndex::truncating(infra::ordinal(row));
}

[[nodiscard]] std::string_view verdict_text(app::RescueVerdict v) noexcept {
    switch (v) {
        case app::RescueVerdict::Applied:
            return " Done";
        case app::RescueVerdict::Reloading:
            return " Reloading the core";
        case app::RescueVerdict::Written:
            return " Saved to the INI";
        case app::RescueVerdict::NoBackup:
            return " No backup from this boot";
        case app::RescueVerdict::WriteFailed:
            return " The card refused the write";
        case app::RescueVerdict::Refused:
            return " Nothing to change";
        case app::RescueVerdict::kCount:
            break;
    }
    return {};
}

}

void RescuePage::on_enter(PageContext& ctx) {
    TASTY_SEAT_BODY(RescuePage);
    asks_ = ctx.ui_requests;
    clock_ = ctx.clock;
    restore_shown_ = settings_ && settings_->rescue().kept();
}

void RescuePage::on_facts(const SystemFacts&, const SessionFacts&) {
    TASTY_SEAT_BODY(RescuePage);
    restore_shown_ = settings_ && settings_->rescue().kept();
    if (!shown_(focus_))
        focus_ = Row::Keep;
}

PageFacts RescuePage::facts() const {
    TASTY_SEAT_BODY(RescuePage);
    PageFacts f = kDefaultPageFacts;
    f.osd_rows = kFullOsdRows;

    f.allows_global_hotkeys = false;
    return f;
}

MenuMask RescuePage::mask() const {
    TASTY_SEAT_BODY(RescuePage);
    MenuMask m{};
    for (const RowSpec& spec : kRows) {
        if (shown_(spec.row))
            m = m.with(index_of(spec.row));
    }
    return m;
}

std::string_view RescuePage::verdict_line() const noexcept {
    TASTY_SEAT_BODY(RescuePage);
    if (unsent_)
        return " Not sent: try again";
    if (!settings_)
        return " No settings port";
    const RescueSession& rs = settings_->rescue();
    if (rs.awaiting())
        return " Waiting for the answer";
    if (const std::optional<app::RescueVerdict> v = rs.last_verdict())
        return verdict_text(*v);
    return rs.active() ? " Safe picture asked" : " Safe picture not sent";
}

bool RescuePage::walk(PageWalk& out) const {
    TASTY_SEAT_BODY(RescuePage);
    (void)out.page.title.assign(kTitle);
    out.title_arrow = OsdRenderer::kArrowNone;
    const bool hint = settings_ && settings_->rescue().active();
    for (const RowIndex r : rows(osd_height())) {
        const proto::OsdRow at = osd_row_at(r.before());
        PageRow row;
        std::string_view text{};
        bool focused = false;
        if (at == kVerdictRow) {
            text = verdict_line();
        } else if (at == kHintRow && hint) {
            text = kHint;
        } else {
            for (const RowSpec& spec : kRows) {
                if (osd_row_of_(spec.row) != std::optional{at})
                    continue;
                text = spec.label;
                focused = spec.row == focus_;
                break;
            }
        }
        row.classic = classic_row(at, text, ClassicMarks{.inverted = focused});
        if (!out.push(row))
            break;
    }
    return true;
}

void RescuePage::render(OsdRenderer& out) const {
    TASTY_SEAT_BODY(RescuePage);
    Page::render(out);
}

bool RescuePage::describe(app::hd::PageDescription&) const {
    TASTY_SEAT_BODY(RescuePage);
    return false;
}

Transition RescuePage::handle(const UiEvent& ev) {
    TASTY_SEAT_BODY(RescuePage);

    if (ev.buttons.intersects({UiEvent::Menu | UiEvent::Back})) {
        if (settings_ && settings_->rescue().awaiting())
            return Transition{};
        return Transition::pop();
    }
    if (!ev.buttons.intersects({UiEvent::Select}))
        return Transition{};
    return act_(focus_);
}

Transition RescuePage::on_tick(PageContext&) {
    TASTY_SEAT_BODY(RescuePage);
    return Transition{};
}

void RescuePage::set_selection(RowIndex at) {
    TASTY_SEAT_BODY(RescuePage);
    const infra::OptRef<const RowSpec> spec = RowSpan<const RowSpec>{kRows}.find(at);
    if (spec && shown_(spec->row))
        focus_ = spec->row;
}

RowIndex RescuePage::selection() const {
    TASTY_SEAT_BODY(RescuePage);
    return index_of(focus_);
}

bool RescuePage::shown_(Row row) const noexcept {
    TASTY_SEAT_BODY(RescuePage);
    if (row == Row::kCount)
        return false;
    return row != Row::RestorePrevious || restore_shown_;
}

std::optional<proto::OsdRow> RescuePage::osd_row_of_(Row row) const noexcept {
    TASTY_SEAT_BODY(RescuePage);
    if (!shown_(row))
        return std::nullopt;
    RowCount at = kFirstActRow;
    for (const RowSpec& spec : kRows) {
        if (spec.row == row)
            return osd_row_at(at);
        if (shown_(spec.row))
            at += kOneRow;
    }
    return std::nullopt;
}

Transition RescuePage::act_(Row row) {
    TASTY_SEAT_BODY(RescuePage);
    switch (row) {
        case Row::Keep:

            (void)ask_(app::RescueAct::Keep);
            return Transition{};
        case Row::RestorePrevious:
            (void)ask_(app::RescueAct::RestoreBackup);
            return Transition{};
        case Row::GoBack:
            return ask_(app::RescueAct::GoBack) ? Transition::pop() : Transition{};
        case Row::SettingsProfile:
            return Transition::push(PageId::SelectIni);
        case Row::PairBluetooth:
            return Transition::push(PageId::BtPair, PageArg{PairStart::AutoFirst});
        case Row::HdMenuOff:
            turn_hd_off_();
            return Transition{};
        case Row::Reboot:
            ask_reboot_();
            return Transition{};
        case Row::kCount:
            break;
    }
    refusals_.add();
    return Transition{};
}

bool RescuePage::ask_(app::RescueAct act) noexcept {
    TASTY_SEAT_BODY(RescuePage);
    unsent_ = !settings_ || !settings_->rescue().ask(act);
    if (unsent_)
        refusals_.add();
    return !unsent_;
}

void RescuePage::turn_hd_off_() {
    TASTY_SEAT_BODY(RescuePage);
    const svc::IniEdit edit{
        .id = svc::SettingId::OsdStyle,
        .scope = svc::IniScope::global(),
        .edit = svc::SettingEdit::assign(
            svc::SettingValue::number(svc::SettingNumber::of_enum(app::OsdStyle::Classic))
        )
    };
    unsent_ = !settings_ || !clock_ || !settings_->set(edit, clock_->now()) || !settings_->flush();
    if (unsent_)
        refusals_.add();
}

void RescuePage::ask_reboot_() {
    TASTY_SEAT_BODY(RescuePage);
    unsent_ = (settings_ && !settings_->edits_sent_first())
        || !push_ask(asks_, app::UiRequest::Reboot{});
    if (unsent_)
        refusals_.add();
}

std::unique_ptr<Page> make_rescue_page(infra::OptRef<SettingsPort> settings) {
    return std::make_unique<RescuePage>(settings);
}

}
