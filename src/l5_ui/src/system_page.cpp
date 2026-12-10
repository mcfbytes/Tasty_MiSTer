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

#include "app/cmd_verb_sink.h"
#include "app/hd/page_description.h"
#include "app/bitstream_resolve.h"
#include "app/ui_request_ring.h"
#include "app/video_filter_desk.h"
#include "infra/message_sum.h"
#include "infra/opt_ref.h"
#include "ui/draw_classic.h"
#include "ui/free_space.h"
#include "ui/osd_renderer.h"
#include "ui/osd_style_preference.h"
#include "ui/osd_tree.h"
#include "ui/page_ask.h"
#include "ui/page_row.h"
#include "ui/page_walk.h"
#include "ui/page_context.h"
#include "ui/settings/setting_format.h"
#include "ui/settings/settings_port.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

constexpr svc::SettingNumber kOnValue{1};
constexpr svc::SettingNumber kOffValue{0};
constexpr const char kTitle[] = "System Settings";
constexpr const char kStdExit[] = "            exit";

constexpr const char kRowCore[] = " Core                      \x16";
constexpr const char kRowRemap[] = " Remap keyboard            \x16";
constexpr const char kRowJoy[] = " Define joystick buttons   \x16";

constexpr const char kRowVideoProc[] = " Video processing          \x16";
constexpr const char kRowScripts[] = " Scripts                   \x16";
constexpr const char kRowHelp[] = " Help                      \x16";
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
    while (!t.empty() && t.front() == ' ')
        t.remove_prefix(1);
    while (!t.empty() && (t.back() == ' ' || t.back() == '\x16'))
        t.remove_suffix(1);
    return t;
}

struct SystemRowFact {
    SystemItem item;
    proto::OsdRow line;
    std::string_view text;
    std::string_view hd_label;
    std::string_view hd_value;
    app::hd::PageDescription::RowKind kind;
    bool collapses = false;
};

constexpr std::array<SystemRowFact, kSystemItemTotal> kSystemRows{{
    {SystemItem::Core,
     proto::OsdRow{0},
     kRowCore,
     {},
     {},
     app::hd::PageDescription::RowKind::Submenu},
    {SystemItem::SwitchStorage,
     proto::OsdRow{5},
     {},
     {},
     {},
     app::hd::PageDescription::RowKind::Action},
    {SystemItem::RemapKeyboard,
     proto::OsdRow{7},
     kRowRemap,
     {},
     {},
     app::hd::PageDescription::RowKind::Action},
    {SystemItem::DefineJoystick,
     proto::OsdRow{8},
     kRowJoy,
     {},
     {},
     app::hd::PageDescription::RowKind::Submenu},
    {SystemItem::VideoProc,
     proto::OsdRow{9},
     kRowVideoProc,
     {},
     {},
     app::hd::PageDescription::RowKind::Submenu,
     true},
    {SystemItem::AudioEnable,
     proto::OsdRow{10},
     {},
     {},
     {},
     app::hd::PageDescription::RowKind::Value,
     true},
    {SystemItem::AudioFile,
     proto::OsdRow{11},
     {},
     {},
     {},
     app::hd::PageDescription::RowKind::Value,
     true},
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
     app::hd::PageDescription::RowKind::Action},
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

consteval bool system_rows_are_ordinal() {
    if (kSystemRows.size() != infra::ordinal(SystemItem::kCount))
        return false;
    for (std::size_t i = 0; i < kSystemRows.size(); ++i)
        if (infra::ordinal(kSystemRows[i].item) != i)
            return false;
    return true;
}

static_assert(system_rows_are_ordinal(), "kSystemRows names every SystemItem, in ordinal order");

consteval bool system_rows_ascend() {
    std::optional<proto::OsdRow> last{};
    for (const SystemRowFact& r : kSystemRows) {
        if (r.collapses)
            continue;
        if (last && !(*last < r.line))
            return false;
        last = r.line;
    }
    return true;
}

static_assert(system_rows_ascend(), "kSystemRows' fixed lines ascend with its ordinals");

constexpr SystemItem kExtrasAfter = SystemItem::DefineJoystick;
constexpr proto::OsdRow kExtrasBase = kSystemRows[infra::ordinal(kExtrasAfter)].line;

consteval bool collapsing_rows_follow_define_joystick() {
    proto::OsdRow want = kExtrasBase;
    bool ended = false;
    for (std::size_t i = infra::ordinal(kExtrasAfter) + 1; i < kSystemRows.size(); ++i) {
        if (!kSystemRows[i].collapses) {
            ended = true;
            continue;
        }
        want = want + proto::kOneOsdRow;
        if (ended || kSystemRows[i].line != want)
            return false;
    }
    for (std::size_t i = 0; i <= infra::ordinal(kExtrasAfter); ++i)
        if (kSystemRows[i].collapses)
            return false;
    return true;
}

static_assert(
    collapsing_rows_follow_define_joystick(),
    "the collapsing rows sit together right after Define joystick"
);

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

void SystemPage::on_enter(PageContext& ctx) {
    TASTY_SEAT_BODY(SystemPage);
    ctx_ = infra::OptRef<PageContext>{ctx};
    route_ = ctx.route;
    ui_requests_ = ctx.ui_requests;
    scripts_.bind(ctx);
    cores_.bind(ctx);
    filters_ = ctx.filters;
    audio_rows_.bind(ctx);
    first_line_ = viewport_();
}

bool SystemPage::shown_(SystemItem it) const noexcept {
    switch (it) {
        case SystemItem::SaveSettings:
            return session_.core_loaded;
        case SystemItem::UseHd:
            return session_.shows_hd_switch();
        case SystemItem::VideoProc:
            return session_.core_loaded && filters_ && filters_->available();
        case SystemItem::AudioEnable:
        case SystemItem::AudioFile:
            return session_.core_loaded && audio_rows_.shown();
        case SystemItem::Core:
        case SystemItem::SwitchStorage:
        case SystemItem::RemapKeyboard:
        case SystemItem::DefineJoystick:
        case SystemItem::Scripts:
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

MenuMask SystemPage::mask() const {
    TASTY_SEAT_BODY(SystemPage);
    MenuMask m = dense_mask(kSystemItemCount);
    for (const SystemRowFact& r : kSystemRows)
        if (!shown_(r.item))
            m = m.without(system_row_of(r.item));
    return m;
}

RowCount SystemPage::extras_() const noexcept {
    RowCount n{};
    for (const SystemRowFact& r : kSystemRows)
        if (r.collapses && shown_(r.item))
            n += kOneRow;
    return n;
}

RowIndex SystemPage::line_at_(proto::OsdRow base) const noexcept {
    const RowIndex line = row_index_of(base);
    return base > kExtrasBase ? line + extras_() : line;
}

RowIndex SystemPage::line_of_(SystemItem it) const noexcept {
    const SystemRowFact* const fact = find_system_row(it);
    if (fact == nullptr)
        return RowIndex{};
    if (!fact->collapses)
        return line_at_(fact->line);
    RowIndex line = row_index_of(kExtrasBase);
    for (const SystemRowFact& r : kSystemRows) {
        if (!r.collapses || !shown_(r.item))
            continue;
        line += kOneRow;
        if (r.item == it)
            break;
    }
    return line;
}

RowIndex SystemPage::viewport_() const noexcept {
    const RowIndex last_first = row_after(extras_());
    RowIndex first = first_line_ < last_first ? first_line_ : last_first;
    const std::optional<SystemItem> it = system_item_of(sel_);
    if (!it || !shown_(*it))
        return first;
    const RowIndex line = line_of_(*it);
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
constexpr proto::OsdRow kLineGapMid{6};
constexpr std::array<proto::OsdRow, 5>
    kTextOnlyLines{kLineVersion, kLineKernel, kLineStorage, kLineSpace, kLineGapMid};

consteval RowCount fixed_rows() {
    RowCount n{};
    for (const SystemRowFact& r : kSystemRows)
        if (!r.collapses)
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
        if (!fact.collapses && !claim(fact.line))
            return false;
    for (const bool d : drawn)
        if (!d)
            return false;
    return true;
}

static_assert(rows_partition_the_classic_page(), "the item rows and text rows tile the OSD");
}

template <class Visit>
void SystemPage::for_each_row(Visit&& visit) const {
    std::array<char, kClassicRowCap> s{};

    const auto draw_item = [&](SystemItem it, std::string_view text, bool stippled) {
        visit(line_of_(it), it, text, stippled);
    };
    const auto draw_label = [&](SystemItem it) {
        draw_item(it, system_row_label(it), false);
    };
    draw_label(SystemItem::Core);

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
    visit(line_at_(kLineVersion), std::nullopt, std::string_view{s.data()}, false);
    visit(line_at_(kLineKernel), std::nullopt, std::string_view{kernel_row(facts_.kernel)}, false);

    std::string_view storage;
    std::string_view switch_to;
    bool switch_stippled = false;
    if (facts_.storage_usb) {
        storage = "        Storage: USB";
        switch_to = "      Switch to SD card";
    } else if (facts_.storage_sd_fallback) {
        storage = " No USB found, using SD card";
        switch_to = "      Switch to SD card";
    } else {
        storage = "      Storage: SD card";
        switch_to = "        Switch to USB";
        switch_stippled = !facts_.usb_mounted;
    }
    visit(line_at_(kLineStorage), std::nullopt, storage, false);

    const std::string space = "   Available space: "
        + format_free_space(facts_.avail, FreeSpaceStyle::Classic);
    visit(line_at_(kLineSpace), std::nullopt, space, false);
    draw_item(SystemItem::SwitchStorage, switch_to, switch_stippled);

    visit(line_at_(kLineGapMid), std::nullopt, std::string_view{}, false);
    draw_label(SystemItem::RemapKeyboard);
    draw_label(SystemItem::DefineJoystick);

    if (shown_(SystemItem::VideoProc))
        draw_label(SystemItem::VideoProc);
    for (const SystemItem it : {SystemItem::AudioEnable, SystemItem::AudioFile}) {
        if (!shown_(it))
            continue;
        const AudioFilterRows::Row a = *audio_row(it);
        const std::string text = audio_rows_.classic_text(a);
        draw_item(it, text, audio_rows_.stippled(a));
    }
    draw_label(SystemItem::Scripts);
    draw_label(SystemItem::Help);

    draw_item(
        SystemItem::SaveSettings,
        session_.core_loaded ? system_row_label(SystemItem::SaveSettings) : std::string_view{},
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
        visit(line_of_(SystemItem::UseHd), std::nullopt, std::string_view{}, false);
    }
    draw_label(SystemItem::Exit);
}

bool SystemPage::walk(PageWalk& out) const {
    TASTY_SEAT_BODY(SystemPage);
    (void)out.page.title.assign(kTitle);
    out.title_arrow = OsdRenderer::kArrowLeft;

    RowCount total{};
    RowIndex selected{};
    for_each_row([&](RowIndex, std::optional<SystemItem> item, std::string_view text, bool) {
        if (text.empty())
            return;
        if (item.has_value() && item_selected(*item))
            selected = row_after(total);
        total += kOneRow;
    });

    const app::hd::HdWindow win = out.window(selected, total);

    const RowIndex first = viewport_();
    const RowIndex exit_line = line_of_(SystemItem::Exit);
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
    RowIndex at{};
    for_each_row(
        [&](RowIndex line, std::optional<SystemItem> item, std::string_view text, bool stippled) {
            if (text.empty())
                return;
            const RowIndex index = at;
            at += kOneRow;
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
                (void)r.hd.value.assign(audio_rows_.hd_value(*a));
                r.hd.steps = AudioFilterRows::hd_steps(*a);
            }
            r.hd.kind = system_row_kind(item);
            r.hd.enabled = !stippled;
            r.hd.selected = item.has_value() && item_selected(*item);
            (void)out.push(r);
        }
    );

    at = RowIndex{};
    for_each_row(
        [&](RowIndex line, std::optional<SystemItem> item, std::string_view text, bool stippled) {
            if (!text.empty()) {
                const RowIndex index = at;
                at += kOneRow;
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
        }
    );
    return true;
}

Transition SystemPage::handle(const UiEvent& ev) {
    TASTY_SEAT_BODY(SystemPage);

    if (ev.buttons.intersects({UiEvent::Menu})) {
        if (session_.front_end && session_.tree == OsdTree::Classic)
            return open_cores_(false);
        return Transition::close_all();
    }

    if (ev.buttons.intersects({UiEvent::Left})) {
        (void)reboot_release(ev);

        if (session_.front_end)
            return Transition{};
        return Transition::replace(PageId::CoreOptions);
    }

    if (ev.buttons.intersects({UiEvent::Recent}) && item_selected(SystemItem::Core)) {
        return open_cores_(true);
    }

    const std::optional<SystemItem> stepped = system_item_of(sel_);
    if (ev.buttons.intersects({UiEvent::Plus | UiEvent::Minus}) && stepped && shown_(*stepped)) {
        if (const std::optional<AudioFilterRows::Row> a = audio_row(*stepped)) {
            const CycleDir dir = ev.buttons.intersects({UiEvent::Plus}) ? CycleDir::Next
                                                                        : CycleDir::Back;
            audio_rows_.step(*a, dir, session_.tree);
        }
    }
    if (!ev.buttons.intersects({UiEvent::Select}))
        return reboot_release(ev);

    const auto item = system_item_of(sel_);
    if (!item) {
        refusals_.add();
        return Transition{};
    }
    switch (*item) {
        case SystemItem::Core:

            return open_cores_(false);
        case SystemItem::Exit:
            return Transition::leave();
        case SystemItem::Scripts:
            return open_scripts_();
        case SystemItem::SaveSettings: {

            if (!session_.core_loaded) {
                refusals_.add();
                return Transition{};
            }

            if (!push_ask(ui_requests_, app::UiRequest::SaveConfig{})) {
                refusals_.add();
            } else {
                ++published_;
            }
            return Transition::replace(PageId::CoreOptions);
        }
        case SystemItem::Reboot: {

            const RebootHold::Step step = reboot_.hold({ev.repeat_depth});
            if (step.ask_cold && ask_reboot_())
                reboot_.ask_landed();
            return Transition{};
        }
        case SystemItem::Autosave:
            return toggle_autosave_();
        case SystemItem::UseHd:
            return use_hd_();
        case SystemItem::DefineJoystick:

            return Transition::push(PageId::JoyMap);
        case SystemItem::VideoProc:
        case SystemItem::AudioEnable:
        case SystemItem::AudioFile:
            return select_filter_row_(*item);
        case SystemItem::SwitchStorage:
        case SystemItem::RemapKeyboard:
        case SystemItem::Help:

            refusals_.add();
            return Transition{};
        case SystemItem::kCount:

            break;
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

Transition SystemPage::select_filter_row_(SystemItem it) {
    if (!shown_(it)) {
        refusals_.add();
        return Transition{};
    }
    if (const std::optional<AudioFilterRows::Row> a = audio_row(it))
        return audio_rows_.select(*a);
    return Transition::push(PageId::VideoProc);
}

Transition SystemPage::reboot_release(const UiEvent& ev) {
    if (!reboot_.release({ev.repeat_depth}))
        return Transition{};
    if (!settings_sent_()) {
        refusals_.add();
        return Transition{};
    }
    const app::CmdVerb::LoadCore menu{app::kFrontEndImage, app::CmdVerb::RbfOrMra::Rbf};
    if (route_ && route_->on(menu)) {
        ++published_;
    } else {
        refusals_.add();
    }
    return Transition{};
}

Transition SystemPage::use_hd_() {
    if (!session_.shows_hd_switch()) {
        refusals_.add();
        return Transition{};
    }
    if (!write_setting_(svc::SettingId::OsdStyle, svc::SettingNumber::of_enum(app::OsdStyle::Hd)))
        refusals_.add();
    if (style_)
        style_->choose_hd();
    return Transition::close_all();
}

Transition SystemPage::toggle_autosave_() {
    TASTY_SEAT_BODY(SystemPage);
    if (!write_setting_(svc::SettingId::Autosave, session_.autosave ? kOffValue : kOnValue))
        refusals_.add();
    return Transition{};
}

bool SystemPage::write_setting_(svc::SettingId id, svc::SettingNumber value) {
    TASTY_SEAT_BODY(SystemPage);
    if (!ctx_)
        return false;
    SettingAccess access{ctx_->settings, ctx_->clock, infra::OptRef<ConfirmLaunch>{}};
    if (!access.write(id, svc::SettingEdit::assign(svc::SettingValue::number(value))))
        return false;
    ++published_;
    return true;
}

bool SystemPage::settings_sent_() {
    return !ctx_ || !ctx_->settings || ctx_->settings->edits_sent_first();
}

bool SystemPage::ask_reboot_() {
    if (!settings_sent_()) {
        refusals_.add();
        return false;
    }
    if (!push_ask(ui_requests_, app::UiRequest::Reboot{})) {
        refusals_.add();
        return false;
    }
    ++published_;
    return true;
}

Transition SystemPage::open_root_child(PageContext& ctx) {
    TASTY_SEAT_BODY(SystemPage);
    return cores_.open(ctx, false);
}

Transition SystemPage::open_scripts_() {
    TASTY_SEAT_BODY(SystemPage);
    if (!ctx_) {
        refusals_.add();
        return Transition{};
    }
    return scripts_.open(*ctx_);
}

Transition SystemPage::open_cores_(bool recents_first) {
    TASTY_SEAT_BODY(SystemPage);
    if (!ctx_) {
        refusals_.add();
        return Transition{};
    }
    return cores_.open(*ctx_, recents_first);
}

std::unique_ptr<SystemPage> make_system_page(
    const SystemFacts& facts,
    const SessionFacts& session,
    infra::OptRef<OsdStylePreference> style
) {
    return std::make_unique<SystemPage>(facts, session, style);
}

const char* system_row_text(SystemRow r) noexcept {

    const auto text = [](SystemItem it) {
        const std::string_view label = system_row_label(it);
        return label.empty() ? "" : label.data();
    };
    switch (r) {
        case SystemRow::Title:
            return kTitle;
        case SystemRow::Core:
            return text(SystemItem::Core);
        case SystemRow::Remap:
            return text(SystemItem::RemapKeyboard);
        case SystemRow::Joystick:
            return text(SystemItem::DefineJoystick);
        case SystemRow::Scripts:
            return text(SystemItem::Scripts);
        case SystemRow::Help:
            return text(SystemItem::Help);
        case SystemRow::Save:
            return text(SystemItem::SaveSettings);
        case SystemRow::Reboot:
            return text(SystemItem::Reboot);
        case SystemRow::UseHd:
            return text(SystemItem::UseHd);
        case SystemRow::Exit:
            return text(SystemItem::Exit);
    }
    return "";
}

OsdRow system_item_row(SystemItem it) noexcept {
    const SystemRowFact* const row = find_system_row(it);
    return row ? row->line : OsdRow{};
}

}
