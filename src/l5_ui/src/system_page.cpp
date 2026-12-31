// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/system_page.h"

#include <array>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

#include "app/card_check.h"
#include "app/cmd_verb_sink.h"
#include "app/hd/page_description.h"
#include "app/front_end_image.h"
#include "app/identity_latch.h"
#include "app/ui_request_ring.h"
#include "app/video_filter_desk.h"
#include "infra/ascii.h"
#include "infra/message_sum.h"
#include "infra/opt_ref.h"
#include "infra/ordinal_rows.h"
#include "ui/controller_port.h"
#include "ui/draw_classic.h"
#include "ui/free_space.h"
#include "ui/menu_lock.h"
#include "ui/missing_tool.h"
#include "ui/osd_renderer.h"
#include "ui/osd_style_preference.h"
#include "ui/osd_tree.h"
#include "ui/page_ask.h"
#include "ui/page_row.h"
#include "ui/page_walk.h"
#include "ui/page_context.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/settings_port.h"
#include "ui/uart_steps.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

constexpr svc::SettingNumber kOnValue{1};
constexpr svc::SettingNumber kOffValue{0};
constexpr const char kTitle[] = "System Settings";
constexpr const char kStdExit[] = "            exit";

constexpr const char kRowCore[] = " Core                      \x16";
constexpr const char kRowRemap[] = " Remap keyboard            \x16";
constexpr const char kRowButtons[] = " Button/Key remap          \x16";

constexpr const char kRowLock[] = " Lock OSD";
constexpr const char kRowPlayers[] = " Reset player assignment";
constexpr const char kRowReset[] = " Reset settings";

constexpr std::size_t kDefineColumns = 27;
constexpr const char kRowJoy[] = " Define joystick buttons   \x16";

constexpr const char kRowVideoProc[] = " Video processing          \x16";
constexpr const char kRowScripts[] = " Scripts                   \x16";
constexpr const char kRowHelp[] = " Help                      \x16";
constexpr const char kRowAbout[] = " About";
constexpr const char kRowSave[] = " Save settings";
constexpr const char kRowReboot[] = " Reboot (hold \x16 cold reboot)";
constexpr const char kRowUseHd[] = " Use HD OSD";

constexpr std::string_view kRowAutosavePrefix = " Auto-save to SD: ";

constexpr std::string_view kHdRebootLabel = "Reboot";
constexpr std::string_view kHdRebootValue = "hold for cold reboot";

constexpr const char kRowKernelRt[] = "        kernel: RT";
constexpr const char kRowKernelStock[] = "        kernel: non-RT";

const char* kernel_row(KernelRt k) noexcept {
    switch (k) {
        case KernelRt::PreemptRt:
            return kRowKernelRt;
        case KernelRt::NotRt:
            return kRowKernelStock;
        case KernelRt::Unknown:
            break;
    }
    return "";
}

std::string_view plain_label(std::string_view t) noexcept {
    return infra::trim_end_matches(infra::trim_start_matches(t, " "), " \x16");
}

enum class RowSpace : std::uint8_t { Fixed, Extra, FrontEnd };

struct SystemRowFact {
    SystemItem item;
    proto::OsdRow line;
    std::string_view text;
    std::string_view hd_label;
    std::string_view hd_value;
    app::hd::PageDescription::RowKind kind;
    RowSpace space = RowSpace::Fixed;
};

constexpr std::array<SystemRowFact, kSystemItemTotal> kSystemRows{{
    {SystemItem::Core,
     proto::OsdRow{0},
     kRowCore,
     {},
     {},
     app::hd::PageDescription::RowKind::Submenu},
    {SystemItem::LockOsd,
     proto::OsdRow{1},
     kRowLock,
     {},
     {},
     app::hd::PageDescription::RowKind::Action,
     RowSpace::Extra},
    {SystemItem::SwitchStorage,
     proto::OsdRow{5},
     {},
     {},
     {},
     app::hd::PageDescription::RowKind::Action},
    {SystemItem::CheckStorage,
     proto::OsdRow{6},
     " Check storage             \x16",
     {},
     {},
     app::hd::PageDescription::RowKind::Submenu},
    {SystemItem::RemapKeyboard,
     proto::OsdRow{7},
     kRowRemap,
     {},
     {},
     app::hd::PageDescription::RowKind::Submenu,
     RowSpace::FrontEnd},
    {SystemItem::DefineJoystick,
     proto::OsdRow{8},
     kRowJoy,
     {},
     {},
     app::hd::PageDescription::RowKind::Submenu},
    {SystemItem::ButtonRemap,
     proto::OsdRow{9},
     kRowButtons,
     {},
     {},
     app::hd::PageDescription::RowKind::Submenu,
     RowSpace::Extra},
    {SystemItem::ResetPlayers,
     proto::OsdRow{9},
     kRowPlayers,
     {},
     {},
     app::hd::PageDescription::RowKind::Action,
     RowSpace::Extra},
    {SystemItem::Uart,
     proto::OsdRow{9},
     {},
     {},
     {},
     app::hd::PageDescription::RowKind::Submenu,
     RowSpace::Extra},
    {SystemItem::VideoProc,
     proto::OsdRow{9},
     kRowVideoProc,
     {},
     {},
     app::hd::PageDescription::RowKind::Submenu,
     RowSpace::Extra},
    {SystemItem::AudioEnable,
     proto::OsdRow{9},
     {},
     {},
     {},
     app::hd::PageDescription::RowKind::Value,
     RowSpace::Extra},
    {SystemItem::AudioFile,
     proto::OsdRow{9},
     {},
     {},
     {},
     app::hd::PageDescription::RowKind::Value,
     RowSpace::Extra},
    {SystemItem::Scripts,
     proto::OsdRow{9},
     kRowScripts,
     {},
     {},
     app::hd::PageDescription::RowKind::Submenu},
    {SystemItem::Help,
     proto::OsdRow{10},
     kRowHelp,
     {},
     {},
     app::hd::PageDescription::RowKind::Submenu},
    {SystemItem::About,
     proto::OsdRow{11},
     kRowAbout,
     {},
     {},
     app::hd::PageDescription::RowKind::Submenu,
     RowSpace::Extra},
    {SystemItem::ResetSettings,
     proto::OsdRow{11},
     kRowReset,
     {},
     {},
     app::hd::PageDescription::RowKind::Submenu,
     RowSpace::Extra},
    {SystemItem::SaveSettings,
     proto::OsdRow{11},
     kRowSave,
     {},
     {},
     app::hd::PageDescription::RowKind::Submenu},
    {SystemItem::Reboot,
     proto::OsdRow{12},
     kRowReboot,
     kHdRebootLabel,
     kHdRebootValue,
     app::hd::PageDescription::RowKind::Action},
    {SystemItem::Autosave,
     proto::OsdRow{13},
     {},
     kAutosaveLabel,
     {},
     app::hd::PageDescription::RowKind::Value},
    {SystemItem::UseHd,
     proto::OsdRow{14},
     kRowUseHd,
     {},
     {},
     app::hd::PageDescription::RowKind::Action},
    {SystemItem::Exit,
     proto::OsdRow{15},
     kStdExit,
     {},
     {},
     app::hd::PageDescription::RowKind::Action},
}};

static_assert(
    infra::rows_are_ordinal(kSystemRows, &SystemRowFact::item),
    "kSystemRows names every SystemItem, in ordinal order"
);

consteval bool system_rows_in_draw_order() {
    std::optional<SystemRowFact> last{};
    for (const SystemRowFact& r : kSystemRows) {
        const bool shares = last && last->space == RowSpace::Extra;
        if (last && (shares ? r.line < last->line : !(last->line < r.line)))
            return false;
        last = r;
    }
    return true;
}

static_assert(system_rows_in_draw_order(), "kSystemRows' lines follow its ordinals");

[[nodiscard]] constexpr RowIndex moved_by(
    const SystemRowFact& r,
    bool shown,
    RowIndex line
) noexcept {
    if (r.space == RowSpace::Extra && shown)
        return line + kOneRow;
    if (r.space == RowSpace::FrontEnd && !shown)
        return line - kOneRow;
    return line;
}

[[nodiscard]] constexpr const SystemRowFact* find_system_row(SystemItem it) noexcept {
    const std::size_t i = infra::ordinal(it);
    return i < kSystemRows.size() ? &kSystemRows[i] : nullptr;
}

[[nodiscard]] constexpr std::string_view system_row_label(SystemItem it) noexcept {
    const SystemRowFact* const row = find_system_row(it);
    return row ? row->text : std::string_view{};
}

[[nodiscard]] constexpr std::optional<AudioFilterRows::Row> audio_row(SystemItem it) noexcept {
    if (it == SystemItem::AudioEnable)
        return AudioFilterRows::Row::Enable;
    if (it == SystemItem::AudioFile)
        return AudioFilterRows::Row::File;
    return std::nullopt;
}

app::hd::PageDescription::RowKind system_row_kind(std::optional<SystemItem> item) noexcept {
    if (!item.has_value())
        return app::hd::PageDescription::RowKind::Text;
    const SystemRowFact* const row = find_system_row(*item);

    return row ? row->kind : app::hd::PageDescription::RowKind::Action;
}

}

void SystemPage::on_enter(PageCall& at) {
    TASTY_SEAT_BODY(SystemPage);
    core_.reset();
    if (const std::optional<app::SessionIdentity> id = at.ctx.identity.copy()) {
        core_ = CoreFacts{
            .name = id->core,
            .acts = app::declared_settings_acts(id->conf_name.view())
        };
    }
    first_line_ = viewport_(at.view());
}

bool SystemPage::shown_(SystemItem it, const PageView& at) const noexcept {
    switch (it) {
        case SystemItem::About:
            return session_.core_loaded && session_.tree == OsdTree::Classic;
        case SystemItem::SaveSettings:
            return session_.core_loaded && !(core_ && core_->acts == app::SettingsActs::Neither);

        case SystemItem::ResetSettings:
            return session_.core_loaded && core_ && core_->acts != app::SettingsActs::Neither;
        case SystemItem::LockOsd:
            return session_.core_loaded && at.menu.lock.locks_only_by_hand();
        case SystemItem::CheckStorage:
            return session_.front_end_live() && !session_.core_loaded;
        case SystemItem::RemapKeyboard:
            return !session_.core_loaded;
        case SystemItem::Scripts:
            return session_.offers_scripts();
        case SystemItem::ButtonRemap:
            return session_.core_loaded;
        case SystemItem::ResetPlayers:
            return session_.core_loaded && at.ctx.controllers;
        case SystemItem::UseHd:
            return session_.shows_hd_switch();
        case SystemItem::Uart:
            return session_.core_loaded && serial_.view(at);
        case SystemItem::VideoProc:
            return session_.core_loaded && at.ctx.filters && at.ctx.filters->available();
        case SystemItem::AudioEnable:
        case SystemItem::AudioFile:
            return session_.core_loaded && audio_rows_.shown(at);
        case SystemItem::Core:
        case SystemItem::SwitchStorage:
        case SystemItem::DefineJoystick:
        case SystemItem::Help:
        case SystemItem::Reboot:
        case SystemItem::Autosave:
        case SystemItem::Exit:
            return true;
        case SystemItem::kCount:
            break;
    }
    return false;
}

MenuMask SystemPage::mask(const PageView& at) const {
    TASTY_SEAT_BODY(SystemPage);
    MenuMask m = dense_mask(kSystemItemCount);
    for (const SystemRowFact& r : kSystemRows)
        if (!shown_(r.item, at))
            m = m.without(system_row_of(r.item));
    return m;
}

RowIndex SystemPage::line_at_(proto::OsdRow base, const PageView& at) const noexcept {
    RowIndex line = row_index_of(base);
    for (const SystemRowFact& r : kSystemRows)
        if (r.line <= base)
            line = moved_by(r, shown_(r.item, at), line);
    return line;
}

RowIndex SystemPage::line_of_(SystemItem it, const PageView& at) const noexcept {
    const SystemRowFact* const fact = find_system_row(it);
    if (fact == nullptr)
        return RowIndex{};
    RowIndex line = row_index_of(fact->line);
    for (const SystemRowFact& r : kSystemRows) {
        if (r.item == it)
            break;
        line = moved_by(r, shown_(r.item, at), line);
    }
    return line;
}

std::string SystemPage::define_row_() const {
    if (!session_.core_loaded || !core_ || core_->name.empty())
        return std::string{system_row_label(SystemItem::DefineJoystick)};
    std::string row = std::string{" Define "}.append(core_->name.view()).append(" buttons");
    row.resize(kDefineColumns, ' ');
    row.push_back('\x16');
    return row;
}

std::string SystemPage::uart_row_(const PageView& at) const {
    constexpr std::size_t kArrowAt = 27;
    std::string row = std::string{" UART mode ("}.append(uart_mode_name(serial_.live(at).mode));
    row.push_back(')');
    row.resize(kArrowAt, ' ');
    row.push_back(glyph_char(Glyph::SubmenuArrow));
    return row;
}

RowIndex SystemPage::viewport_(const PageView& at) const noexcept {
    const RowIndex last_first = line_of_(SystemItem::Exit, at) + kOneRow - kFullOsdRows;
    RowIndex first = first_line_ < last_first ? first_line_ : last_first;
    const std::optional<SystemItem> it = system_item_of(sel_);
    if (!it || !shown_(*it, at))
        return first;
    const RowIndex line = line_of_(*it, at);
    if (line < first)
        return line;
    if (line >= first + kFullOsdRows)
        return line - kFullOsdRows + kOneRow;
    return first;
}

namespace {

constexpr proto::OsdRow kLineVersion{1};
constexpr proto::OsdRow kLineKernel{2};
constexpr proto::OsdRow kLineStorage{3};
constexpr proto::OsdRow kLineSpace{4};
constexpr std::array<proto::OsdRow, 4>
    kTextOnlyLines{kLineVersion, kLineKernel, kLineStorage, kLineSpace};

consteval RowCount fixed_rows() {
    RowCount n{};
    for (const SystemRowFact& r : kSystemRows)
        if (r.space != RowSpace::Extra)
            n += kOneRow;
    return n;
}

inline constexpr std::size_t kClassicPageRows = std::size(kTextOnlyLines) + fixed_rows().size();
static_assert(
    RowCount::truncating(kClassicPageRows) == kFullOsdRows,
    "the fixed item rows and the text-only rows fill the classic page"
);

consteval bool rows_partition_the_classic_page() {
    std::array<bool, kClassicPageRows> drawn{};
    const auto claim = [&drawn](proto::OsdRow row) {
        for (std::size_t i = 0; i < drawn.size(); ++i) {
            if (row != proto::OsdRow::saturating(i))
                continue;
            if (drawn[i])
                return false;
            drawn[i] = true;
            return true;
        }
        return false;
    };
    for (const proto::OsdRow row : kTextOnlyLines)
        if (!claim(row))
            return false;
    for (const SystemRowFact& fact : kSystemRows)
        if (fact.space != RowSpace::Extra && !claim(fact.line))
            return false;
    for (const bool d : drawn)
        if (!d)
            return false;
    return true;
}

static_assert(rows_partition_the_classic_page(), "the item rows and text rows tile the OSD");
}

template <class Visit>
void SystemPage::for_each_row(Visit&& visit, const PageView& at) const {
    std::array<char, kClassicRowCap> s{};

    const auto draw_item = [&](SystemItem it, std::string_view text, bool stippled) {
        visit(line_of_(it, at), it, text, stippled);
    };
    const auto draw_label = [&](SystemItem it) {
        draw_item(it, system_row_label(it), false);
    };
    draw_label(SystemItem::Core);
    if (shown_(SystemItem::LockOsd, at))
        draw_label(SystemItem::LockOsd);

    if (!facts_.os_version.empty()) {
        std::snprintf(
            s.data(),
            s.size(),
            " MiSTer v%s,  OS v%s",
            facts_.version.c_str(),
            facts_.os_version.c_str()
        );
    } else {
        std::snprintf(s.data(), s.size(), "       MiSTer v%s", facts_.version.c_str());
    }
    visit(line_at_(kLineVersion, at), std::nullopt, std::string_view{s.data()}, false);
    visit(
        line_at_(kLineKernel, at),
        std::nullopt,
        std::string_view{kernel_row(facts_.kernel)},
        false
    );

    std::string_view storage = "      Storage: SD card";
    if (facts_.storage_usb) {
        storage = "        Storage: USB";
    } else if (facts_.storage_sd_fallback) {
        storage = " No USB found, using SD card";
    }
    const std::string_view switch_to = storage_.target(facts_, at) == app::StorageDevice::Usb
        ? "        Switch to USB"
        : "      Switch to SD card";
    visit(line_at_(kLineStorage, at), std::nullopt, storage, false);

    const std::string space = "   Available space: "
        + format_free_space(facts_.avail, FreeSpaceStyle::Classic);
    visit(line_at_(kLineSpace, at), std::nullopt, space, false);
    draw_item(SystemItem::SwitchStorage, switch_to, storage_.blocked(facts_, at));

    if (shown_(SystemItem::CheckStorage, at)) {
        draw_item(
            SystemItem::CheckStorage,
            system_row_label(SystemItem::CheckStorage),
            app::checker_of(facts_.tools) == app::CardChecker::None
        );
    } else {
        visit(line_of_(SystemItem::CheckStorage, at), std::nullopt, std::string_view{}, false);
    }

    if (shown_(SystemItem::RemapKeyboard, at))
        draw_label(SystemItem::RemapKeyboard);
    draw_item(SystemItem::DefineJoystick, define_row_(), false);
    if (shown_(SystemItem::ButtonRemap, at))
        draw_label(SystemItem::ButtonRemap);
    if (shown_(SystemItem::ResetPlayers, at))
        draw_label(SystemItem::ResetPlayers);
    if (shown_(SystemItem::Uart, at))
        draw_item(SystemItem::Uart, uart_row_(at), !facts_.tools.has(app::ImageTool::Uartmode));

    if (shown_(SystemItem::VideoProc, at))
        draw_label(SystemItem::VideoProc);
    for (const SystemItem it : {SystemItem::AudioEnable, SystemItem::AudioFile}) {
        if (!shown_(it, at))
            continue;
        const AudioFilterRows::Row a = *audio_row(it);
        const std::string text = audio_rows_.classic_text(a, at);
        draw_item(it, text, audio_rows_.stippled(a, at));
    }

    if (shown_(SystemItem::Scripts, at)) {
        draw_label(SystemItem::Scripts);
    } else {
        visit(line_of_(SystemItem::Scripts, at), std::nullopt, std::string_view{}, false);
    }
    draw_label(SystemItem::Help);
    if (shown_(SystemItem::About, at))
        draw_label(SystemItem::About);

    if (shown_(SystemItem::ResetSettings, at)) {
        draw_item(
            SystemItem::ResetSettings,
            system_row_label(SystemItem::ResetSettings),
            core_->acts == app::SettingsActs::SaveOnly
        );
    }

    draw_item(
        SystemItem::SaveSettings,
        shown_(SystemItem::SaveSettings, at) ? system_row_label(SystemItem::SaveSettings)
                                             : std::string_view{},
        false
    );

    if (const auto tail = reboot_.tail()) {
        draw_item(SystemItem::Reboot, *tail, false);
    } else {
        draw_label(SystemItem::Reboot);
    }
    const std::string autosave_row = std::string{kRowAutosavePrefix}.append(
        autosave_word(session_.autosave)
    );
    draw_item(SystemItem::Autosave, autosave_row, false);

    if (session_.shows_hd_switch()) {
        draw_label(SystemItem::UseHd);
    } else {
        visit(line_of_(SystemItem::UseHd, at), std::nullopt, std::string_view{}, false);
    }
    draw_label(SystemItem::Exit);
}

bool SystemPage::walk(PageWalk& out, const PageView& at) const {
    TASTY_SEAT_BODY(SystemPage);
    (void)out.page.title.assign(kTitle);
    out.title_arrow = OsdRenderer::kArrowLeft;

    RowCount total{};
    RowIndex selected{};
    for_each_row(
        [&](RowIndex, std::optional<SystemItem> item, std::string_view text, bool) {
            if (text.empty())
                return;
            if (item.has_value() && item_selected(*item))
                selected = row_after(total);
            total += kOneRow;
        },
        at
    );

    const app::hd::HdWindow win = out.window(selected, total);

    const RowIndex first = viewport_(at);
    const RowIndex exit_line = line_of_(SystemItem::Exit, at);
    const auto physical = [&](RowIndex line) -> std::optional<proto::OsdRow> {
        if (line < first || line - first >= kFullOsdRows)
            return std::nullopt;
        return osd_row_at(line - first);
    };
    const auto classic = [&](proto::OsdRow row,
                             RowIndex line,
                             std::optional<SystemItem> item,
                             std::string_view text,
                             bool stippled) {
        std::optional<Glyph> side{};
        if (row == proto::OsdRow{} && first != RowIndex{})
            side = Glyph::ArrowUp;
        if (row == last_osd_row(kFullOsdRows) && line != exit_line)
            side = Glyph::ArrowDown;

        std::optional<OsdRenderer::Arrow> arrow{};
        if (line != exit_line)
            arrow = OsdRenderer::kArrowNone;
        return classic_row(
            row,
            text,
            {.inverted = item.has_value() && item_selected(*item),
             .stippled = stippled,
             .leftchar = side,
             .arrow = arrow}
        );
    };

    const RowRange window = rows(win.start, win.len);
    RowIndex row_no{};
    for_each_row(
        [&](RowIndex line, std::optional<SystemItem> item, std::string_view text, bool stippled) {
            if (text.empty())
                return;
            const RowIndex index = row_no;
            row_no += kOneRow;
            if (!window.contains(index))
                return;
            PageRow r;
            if (const std::optional<proto::OsdRow> row = physical(line))
                r.classic = classic(*row, line, item, text, stippled);
            r.has_hd = true;

            const SystemRowFact* const fact = item.has_value() ? find_system_row(*item) : nullptr;
            if (fact != nullptr && !fact->hd_label.empty()) {
                (void)r.hd.label.assign(fact->hd_label);
                (void)r.hd.value.assign(fact->hd_value);
            } else {
                (void)r.hd.label.assign(plain_label(text));
            }
            if (item == SystemItem::Autosave) {
                (void)r.hd.label.assign(kAutosaveLabel);
                (void)r.hd.value.assign(autosave_word(session_.autosave));
            }
            if (const std::optional<AudioFilterRows::Row> a = item.has_value() ? audio_row(*item)
                                                                               : std::nullopt) {
                (void)r.hd.label.assign(audio_rows_.hd_label(*a));
                (void)r.hd.value.assign(audio_rows_.hd_value(*a, at));
                r.hd.steps = AudioFilterRows::hd_steps(*a);
            }
            r.hd.kind = system_row_kind(item);
            r.hd.enabled = !stippled;
            r.hd.selected = item.has_value() && item_selected(*item);
            (void)out.push(r);
        },
        at
    );

    row_no = RowIndex{};
    for_each_row(
        [&](RowIndex line, std::optional<SystemItem> item, std::string_view text, bool stippled) {
            if (!text.empty()) {
                const RowIndex index = row_no;
                row_no += kOneRow;
                if (window.contains(index))
                    return;
            }
            const std::optional<proto::OsdRow> row = physical(line);
            if (!row)
                return;
            PageRow r;
            r.classic = classic(*row, line, item, text, stippled);
            r.has_hd = false;
            (void)out.push(r);
        },
        at
    );
    return true;
}

std::optional<Transition> SystemPage::on_answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(SystemPage);
    if (const std::optional<Transition> said = scripts_.answer(answer, at))
        return said;
    if (const std::optional<Transition> said = cores_.answer(answer, at))
        return said;
    if (const std::optional<Transition> said = docs_.answer(answer, at))
        return said;
    if (const std::optional<Transition> said = audio_rows_.answer(answer, at))
        return said;
    return reset_.answer(answer, at);
}

Transition SystemPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(SystemPage);

    if (ev.buttons.intersects({UiEvent::Menu})) {
        if (session_.front_end && session_.tree == OsdTree::Classic)
            return open_cores_(false, at);
        return Transition::close_all();
    }

    if (ev.buttons.intersects({UiEvent::Left})) {
        (void)reboot_release(ev, at);

        if (session_.front_end) {
            return session_.tree == OsdTree::Classic ? Transition::replace(PageId::Misc)
                                                     : Transition{};
        }
        return Transition::core_root();
    }

    if (ev.buttons.intersects({UiEvent::Recent}) && item_selected(SystemItem::Core)) {
        return open_cores_(true, at);
    }

    const std::optional<SystemItem> stepped = system_item_of(sel_);
    if (ev.buttons.intersects({UiEvent::Plus | UiEvent::Minus})
        && stepped
        && shown_(*stepped, at.view())) {
        if (const std::optional<AudioFilterRows::Row> a = audio_row(*stepped)) {
            const CycleDir dir = ev.buttons.intersects({UiEvent::Plus}) ? CycleDir::Next
                                                                        : CycleDir::Back;
            audio_rows_.step(*a, dir, session_.tree, at);
        }
    }
    if (!ev.buttons.intersects({UiEvent::Select}))
        return reboot_release(ev, at);

    const auto item = system_item_of(sel_);
    if (!item) {
        refusals_.add();
        return Transition{};
    }
    switch (*item) {
        case SystemItem::Core:

            return open_cores_(false, at);
        case SystemItem::Exit:
            return Transition::leave();
        case SystemItem::Scripts:
            if (!shown_(SystemItem::Scripts, at.view())) {
                refusals_.add();
                return Transition{};
            }
            return open_scripts_(at);
        case SystemItem::LockOsd:
            return lock_osd_(at);
        case SystemItem::ResetPlayers:
            return reset_players_(at);
        case SystemItem::ResetSettings:
            return reset_settings_(at);
        case SystemItem::SaveSettings: {

            if (!shown_(SystemItem::SaveSettings, at.view())) {
                refusals_.add();
                return Transition{};
            }

            if (!push_ask(at.ctx.ui_requests, app::UiRequest::SaveConfig{})) {
                refusals_.add();
            } else {
                published_.add();
            }
            return Transition::core_root();
        }
        case SystemItem::Reboot: {

            const RebootHold::Step step = reboot_.hold({ev.repeat_depth});
            if (step.ask_cold && ask_reboot_(at))
                reboot_.ask_landed();
            return Transition{};
        }
        case SystemItem::Autosave:
            return toggle_autosave_(at);
        case SystemItem::UseHd:
            return use_hd_(at);
        case SystemItem::DefineJoystick:

            return Transition::push(PageId::JoyMap);
        case SystemItem::Uart:
            return open_uart_(at);
        case SystemItem::About:

            if (!shown_(*item, at.view()))
                break;
            return Transition::push(PageId::About);
        case SystemItem::VideoProc:
        case SystemItem::AudioEnable:
        case SystemItem::AudioFile:
            return select_filter_row_(*item, at);
        case SystemItem::SwitchStorage:

            if (settings_sent_(at))
                storage_.press(facts_, at);
            else
                refusals_.add();
            return Transition{};
        case SystemItem::RemapKeyboard:

            if (!shown_(*item, at.view()))
                break;
            return Transition::push(PageId::KbdMap, PageArg{svc::KeyHash{}});
        case SystemItem::CheckStorage:

            if (!shown_(*item, at.view()))
                break;
            return Transition::push(PageId::StorageCheck);
        case SystemItem::ButtonRemap:

            if (!shown_(*item, at.view()))
                break;
            return Transition::push(PageId::ButtonRemap);
        case SystemItem::Help:
            return docs_.open(at);
        case SystemItem::kCount:

            break;
    }

    refusals_.add();
    return Transition{};
}

Transition SystemPage::open_uart_(PageCall& at) {
    if (shown_(SystemItem::Uart, at.view())) {
        if (facts_.tools.has(app::ImageTool::Uartmode))
            return Transition::push(PageId::Uart);
        if (const std::optional<Transition> said = open_missing_tool_notice(
                at,
                app::ImageTool::Uartmode
            ))
            return *said;
    }
    refusals_.add();
    return Transition{};
}

RebootHold::Step RebootHold::hold(RepeatDepth depth) noexcept {
    TASTY_SEAT_BODY(RebootHold);
    if (phase_ == Phase::Idle)
        phase_ = Phase::Sliding;
    slide_ = ColdSlide::at(depth);

    return Step{slide_, phase_ != Phase::ColdSent && ColdSlide::past_head(depth)};
}

bool RebootHold::release(RepeatDepth depth) noexcept {
    TASTY_SEAT_BODY(RebootHold);
    if (phase_ == Phase::Idle || !depth.released())
        return false;
    phase_ = Phase::Idle;
    slide_ = ColdSlide{};
    return true;
}

Transition SystemPage::select_filter_row_(SystemItem it, PageCall& at) {
    if (!shown_(it, at.view())) {
        refusals_.add();
        return Transition{};
    }
    if (const std::optional<AudioFilterRows::Row> a = audio_row(it))
        return audio_rows_.select(*a, at);
    return Transition::push(PageId::VideoProc);
}

Transition SystemPage::reboot_release(const UiEvent& ev, PageCall& at) {
    if (!reboot_.release({ev.repeat_depth}))
        return Transition{};
    if (!settings_sent_(at)) {
        refusals_.add();
        return Transition{};
    }
    const app::CmdVerb::LoadCore menu{app::kFrontEndImage, app::CmdVerb::RbfOrMra::Rbf};
    if (at.ctx.route && at.ctx.route->on(menu)) {
        published_.add();
    } else {
        refusals_.add();
    }
    return Transition{};
}

Transition SystemPage::lock_osd_(PageCall& at) {
    TASTY_SEAT_BODY(SystemPage);
    if (!shown_(SystemItem::LockOsd, at.view())) {
        refusals_.add();
        return Transition{};
    }
    at.menu.lock.lock_now();
    return Transition::close_all();
}

Transition SystemPage::reset_players_(PageCall& at) {
    TASTY_SEAT_BODY(SystemPage);
    if (!shown_(SystemItem::ResetPlayers, at.view())) {
        refusals_.add();
        return Transition{};
    }
    at.ctx.controllers->reset_players();
    published_.add();
    return Transition::close_all();
}

Transition SystemPage::reset_settings_(PageCall& at) {
    TASTY_SEAT_BODY(SystemPage);
    if (!shown_(SystemItem::ResetSettings, at.view())
        || core_->acts != app::SettingsActs::SaveAndReset) {
        refusals_.add();
        return Transition{};
    }
    return reset_.open(session_.conf_gen, at);
}

Transition SystemPage::use_hd_(PageCall& at) {
    if (!session_.shows_hd_switch()) {
        refusals_.add();
        return Transition{};
    }
    if (!write_setting_(
            svc::SettingId::OsdStyle,
            svc::SettingNumber::of_enum(app::OsdStyle::Hd),
            at
        ))
        refusals_.add();
    at.menu.style.choose_hd();
    return Transition::close_all();
}

Transition SystemPage::toggle_autosave_(PageCall& at) {
    TASTY_SEAT_BODY(SystemPage);
    if (!write_setting_(svc::SettingId::Autosave, session_.autosave ? kOffValue : kOnValue, at))
        refusals_.add();
    return Transition{};
}

bool SystemPage::write_setting_(svc::SettingId id, svc::SettingNumber value, PageCall& at) {
    TASTY_SEAT_BODY(SystemPage);
    SettingAccess access{};
    if (!access.write(id, svc::SettingEdit::assign(svc::SettingValue::number(value)), at))
        return false;
    published_.add();
    return true;
}

bool SystemPage::settings_sent_(PageCall& at) {
    return !at.ctx.settings || at.ctx.settings->edits_sent_first();
}

bool SystemPage::ask_reboot_(PageCall& at) {
    if (!settings_sent_(at)) {
        refusals_.add();
        return false;
    }
    if (!push_ask(at.ctx.ui_requests, app::UiRequest::Reboot{})) {
        refusals_.add();
        return false;
    }
    published_.add();
    return true;
}

Transition SystemPage::open_root_child(PageCall& at) {
    TASTY_SEAT_BODY(SystemPage);
    return cores_.open(false, at);
}

Transition SystemPage::open_scripts_(PageCall& at) {
    TASTY_SEAT_BODY(SystemPage);
    return scripts_.open(at);
}

Transition SystemPage::open_cores_(bool recents_first, PageCall& at) {
    TASTY_SEAT_BODY(SystemPage);
    return cores_.open(recents_first, at);
}

std::unique_ptr<SystemPage> make_system_page(
    const SystemFacts& facts,
    const SessionFacts& session
) {
    return std::make_unique<SystemPage>(facts, session);
}

}
