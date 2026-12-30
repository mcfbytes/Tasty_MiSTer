// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/browser_page.h"

#include <linux/input-event-codes.h>

#include <algorithm>
#include <cstddef>
#include <cstring>
#include <limits>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "app/core_names_load.h"
#include "app/hd/hd_window.h"
#include "app/hd/icon_id.h"
#include "app/hd/page_description.h"
#include "app/recents/recents_store.h"
#include "infra/ascii.h"
#include "infra/byte_count.h"
#include "infra/opt_ref.h"
#include "infra/utf8.h"
#include "ui/browse_source.h"
#include "ui/centre_in.h"
#include "ui/draw_classic.h"
#include "ui/page_row.h"
#include "ui/page_walk.h"
#include "ui/key_decoder.h"
#include "ui/navigator.h"
#include "ui/osd_renderer.h"
#include "ui/page_context.h"
#include "ui/ui_event.h"
#include "ui/browser_entry.h"

namespace mister::ui {

namespace {

constexpr char kMoreMarker = 22;

constexpr std::size_t kZipSuffixChars = 4;

constexpr std::size_t kDatecodeColumns = 8;
constexpr std::size_t kDatecodeChars = kDatecodeColumns - 2;

constexpr std::string_view kClearingRow = "    Clearing the recents";

constexpr std::string_view kEmptyFolderText = "No files in ";
constexpr std::string_view kMissingFolderText = "Folder not found: ";
constexpr std::string_view kCardRootName = "the card";
constexpr infra::ByteCount kHelpNameFloor{32};

std::string empty_state_text(const BrowserSession& s) {
    const std::string_view path = s.path();
    const std::size_t slash = path.rfind('/');
    const std::string_view name = path.empty() ? kCardRootName
        : slash == std::string_view::npos      ? path
                                               : path.substr(slash + 1);
    std::string out{s.folder_missing() ? kMissingFolderText : kEmptyFolderText};
    out.append(name);
    return out;
}

std::string blank_row() {
    return std::string(kDirectoryRowColumns, ' ');
}

std::string empty_list_row(RowCount i, std::string_view home) {
    constexpr std::string_view kNoFiles = "          No files!";
    constexpr std::string_view kMissing = "      Missing directory:";
    constexpr RowCount kMissingRow{6};
    constexpr RowCount kHomeRow{8};
    constexpr std::size_t kHomeColumns = 27;
    std::string s = blank_row();
    if (i.empty())
        s.replace(0, kNoFiles.size(), kNoFiles);
    if (home.empty())
        return s;
    if (i == kMissingRow)
        s.replace(0, kMissing.size(), kMissing);
    if (i == kHomeRow) {
        const std::string_view shown = home.substr(0, kHomeColumns);
        s.replace(1 + CentreIn{kHomeColumns}.before(shown.size()), shown.size(), shown);
    }
    return s;
}

struct DisplayStem {
    std::string_view view;
    std::size_t prefix = 0;
    std::size_t suffix = 0;

    [[nodiscard]] std::string str() const { return std::string{view}; }

    [[nodiscard]] std::size_t length() const noexcept { return prefix + view.size() + suffix; }
};

bool is_nameable(const BrowserEntry& e) noexcept {
    return e.kind == EntryKind::File
        && (infra::iends_with(e.name, ".rbf")
            || infra::iends_with(e.name, ".mgl")
            || infra::iends_with(e.name, ".mra"));
}

DisplayStem display_stem(const BrowserEntry& e, bool cores, const EntryLook& look) noexcept {
    const std::string_view name{e.altname};
    if (e.is_dir() && cores && !name.empty() && name.front() == '_')
        return DisplayStem{name.substr(1), 1, 0};
    if (e.is_zip_dir() && name.size() > kZipSuffixChars)
        return DisplayStem{name.substr(0, name.size() - kZipSuffixChars), 0, kZipSuffixChars};
    if (look.names && is_nameable(e)) {
        if (const auto shown = look.names->display_name(name))
            return DisplayStem{*shown, 0, 0};
    }
    return DisplayStem{name, 0, 0};
}

std::string_view second_line_of(const BrowserEntry& e, bool cores, const EntryLook& look) noexcept {
    constexpr std::size_t kOneLine = 28;
    constexpr std::size_t kLine = 27;
    if (e.is_dir() || (!look.hide_datecode && !e.datecode.empty()))
        return {};
    const std::string_view name = display_stem(e, cores, look).view;
    if (name.size() <= kOneLine)
        return {};
    return name.substr(name.size() - std::min(name.size() - kLine, kLine));
}

}

std::string display_name(const BrowserEntry& e, bool cores, const EntryLook& look) {
    constexpr std::size_t kNameCol = 1;
    constexpr std::size_t kNameTrimAt = 28;
    constexpr std::size_t kNameTrimmed = 27;
    constexpr std::size_t kUpTagCol = 19;
    constexpr std::size_t kDatecodeCol = 19;
    constexpr std::size_t kKindTagCol = 22;
    constexpr std::size_t kDatecodeMarkAt = 19;
    constexpr std::string_view kUpTag = " <UP-DIR>";
    constexpr std::string_view kZipTag = " <ZIP>";
    constexpr std::string_view kDirTag = " <DIR>";
    std::string s = blank_row();

    const DisplayStem stem = display_stem(e, cores, look);
    const std::size_t trim = stem.length() > kNameTrimAt ? kNameTrimmed : stem.length();
    std::size_t len = trim - stem.prefix - stem.suffix;
    if (len > stem.view.size())
        len = stem.view.size();
    if (stem.length() > kNameTrimAt)
        s[kNameTrimAt] = kMoreMarker;
    std::memcpy(s.data() + kNameCol, stem.view.data(), len);
    switch (e.kind) {
        case EntryKind::UpDir:
            std::memcpy(s.data() + kUpTagCol, kUpTag.data(), kUpTag.size());
            break;
        case EntryKind::ZipDir:
            std::memcpy(s.data() + kKindTagCol, kZipTag.data(), kZipTag.size());
            break;
        case EntryKind::Dir:
        case EntryKind::Recent:
            std::memcpy(s.data() + kKindTagCol, kDirTag.data(), kDirTag.size());
            break;
        case EntryKind::File: {
            if (look.hide_datecode || e.datecode.empty())
                break;

            const auto digit = [&](std::size_t i) {
                return i < kDatecodeChars && e.datecode.size() > i ? e.datecode[i] : ' ';
            };
            char* d = s.data() + kDatecodeCol;
            *d++ = ' ';
            *d++ = e.datecode[0];
            *d++ = digit(1);
            *d++ = '.';
            *d++ = digit(2);
            *d++ = digit(3);
            *d++ = '.';
            *d++ = digit(4);
            *d = digit(5);
            if (stem.length() >= kDatecodeMarkAt) {
                s[kDatecodeMarkAt] = kMoreMarker;
                s[kNameTrimAt] = ' ';
            }
            break;
        }
    }
    return s;
}

std::string hd_entry_label(const BrowserEntry& e, bool cores, const EntryLook& look) {
    if (e.is_up())
        return "Up";
    return display_stem(e, cores, look).str();
}

namespace {

std::optional<ScrollLine> browse_line(
    const BrowserEntry& e,
    bool cores,
    const EntryLook& look,
    bool browse_expand
) noexcept {
    constexpr proto::OsdColCount kFileColumns{30};
    constexpr proto::OsdColCount kDirColumns{23};
    constexpr proto::OsdColCount kDatedColumns{20};
    constexpr std::size_t kExpandedScrollAt = 55;
    std::string_view name{e.altname};
    if (look.names && is_nameable(e)) {
        if (const auto shown = look.names->display_name(name))
            name = *shown;
    }
    proto::OsdColCount columns = kFileColumns;
    if (e.is_dir()) {
        columns = kDirColumns;
        if (cores && name.starts_with('_'))
            name.remove_prefix(1);
    } else if (!look.hide_datecode && !e.datecode.empty()) {
        columns = kDatedColumns;
    } else if (browse_expand && name.size() < kExpandedScrollAt) {
        return std::nullopt;
    }
    return ScrollLine{.head = {}, .name = name, .max_len = columns};
}

app::hd::IconId icon_of(const BrowserEntry& e) noexcept {
    switch (e.kind) {
        case EntryKind::Recent:
            return app::hd::IconId::Recent;
        case EntryKind::UpDir:
            return app::hd::IconId::Up;
        case EntryKind::ZipDir:
            return app::hd::IconId::Archive;
        case EntryKind::Dir:
            return app::hd::IconId::Folder;
        case EntryKind::File:
            return app::hd::IconId::None;
    }
    return app::hd::IconId::None;
}

std::string hd_date_value(const std::string& datecode) {

    if (datecode.find_first_not_of('-') == std::string::npos)
        return {};
    const auto at = [&](std::size_t i) {
        return i < datecode.size() ? datecode[i] : ' ';
    };
    std::string s;
    s.reserve(kDatecodeColumns);
    s.push_back(at(0));
    s.push_back(at(1));
    s.push_back('.');
    s.push_back(at(2));
    s.push_back(at(3));
    s.push_back('.');
    s.push_back(at(4));
    s.push_back(at(5));
    while (!s.empty() && s.back() == ' ')
        s.pop_back();
    return s;
}

}

char browser_ascii_key(proto::KeyCode code) noexcept {
    if (code.is_release())
        return 0;
    const svc::EvdevCode k = svc::EvdevCode::of(code);
    constexpr svc::EvdevRun kDigits{svc::EvdevCode{KEY_1}, svc::EvdevCode{KEY_9}};
    constexpr svc::EvdevRun kRow1Keys{svc::EvdevCode{KEY_Q}, svc::EvdevCode{KEY_P}};
    constexpr svc::EvdevRun kRow2Keys{svc::EvdevCode{KEY_A}, svc::EvdevCode{KEY_L}};
    constexpr svc::EvdevRun kRow3Keys{svc::EvdevCode{KEY_Z}, svc::EvdevCode{KEY_M}};
    if (const auto i = kDigits.place_of(k))
        return static_cast<char>('1' + *i);
    if (k == svc::EvdevCode{KEY_0})
        return '0';
    constexpr const char* kRow1 = "QWERTYUIOP";
    constexpr const char* kRow2 = "ASDFGHJKL";
    constexpr const char* kRow3 = "ZXCVBNM";
    if (const auto i = kRow1Keys.place_of(k))
        return kRow1[*i];
    if (const auto i = kRow2Keys.place_of(k))
        return kRow2[*i];
    if (const auto i = kRow3Keys.place_of(k))
        return kRow3[*i];
    return 0;
}

void BrowserPage::follow_menu_(const PageContext& ctx) noexcept {
    session_.view().set_policy(ctx.menu.viewport);
    browse_expand_ = ctx.menu.viewport.browse_expand;
    hide_datecode_ = ctx.menu.hide_datecode;
}

EntryLook BrowserPage::look_() const noexcept {
    EntryLook look{.hide_datecode = hide_datecode_};
    if (names_)
        look.names = infra::OptRef<const svc::CoreNames>{*names_};
    return look;
}

void BrowserPage::load_names_(const PageContext& ctx) {
    names_ = app::load_core_names(ctx.files);
}

Transition BrowserPage::on_tick(PageCall& at) {
    TASTY_SEAT_BODY(BrowserPage);
    follow_menu_(at.ctx);
    if (!clear_.leaves_now(at))
        return Transition{};
    redrawn_ = now(at.view());
    key_held_ = false;
    return leave_recents_(at);
}

void BrowserPage::on_enter(PageCall& at) {
    TASTY_SEAT_BODY(BrowserPage);
    tree_ = at.ctx.session.tree;
    front_end_ = at.ctx.session.front_end;
    redrawn_ = now(at.view());
    follow_menu_(at.ctx);
    if (req_.scan.cores_only)
        load_names_(at.ctx);

    (void)session_.open(*at.ctx.storage, static_cast<BrowserSession::Request&&>(req_));

    if (session_.request().recents_first)
        (void)open_recents_list(at);
    make_room_();
}

bool BrowserPage::walk(PageWalk& out, const PageView& at) const {
    TASTY_SEAT_BODY(BrowserPage);
    const bool cores = session_.request().scan.cores_only;
    const bool recents = session_.recents_active();
    (void)out.page.title.assign(
        recents ? recents_title_() : std::string_view{cores ? "Cores" : "Select"}
    );
    out.title_arrow = OsdRenderer::kArrowNone;
    if (clear_.clearing()) {
        walk_clearing_(out);
        return true;
    }

    const RowSpan<const BrowserEntry> entries{session_.entries()};
    const RowCount count = entries.size();
    const RowIndex end = row_after(count);
    const RowCount height = height_;
    const RowIndex first = session_.view().viewport().first;
    const RowIndex selected = session_.view().viewport().selected;
    const EntryLook look = recents ? EntryLook{} : look_();
    const bool nothing = count.empty() && !recents;
    const std::string_view games_home = session_.home();
    const std::string_view home_leaf = session_.filter().empty()
        ? games_home.substr(games_home.rfind('/') + 1)
        : std::string_view{};

    const app::hd::HdWindow win = out.window(selected, count);
    const RowRange hd_rows = rows(win.start, win.len);

    if (!session_.filter().empty())
        (void)out.page.footer.assign(session_.filter());
    out.page.letter = app::hd::GroupLetter::of(session_.selected_group());

    const std::string_view second = second_line_();
    const RowCount second_at = selected - first + kOneRow;
    const auto entry_at = [&](RowCount i) {
        return !second.empty() && i >= second_at ? first + i - kOneRow : first + i;
    };
    const auto line_of = [&](RowIndex k) -> std::optional<RowCount> {
        if (k < first)
            return std::nullopt;
        const RowCount i = k - first + (!second.empty() && k > selected ? kOneRow : RowCount{});
        return i < height ? std::optional<RowCount>{i} : std::nullopt;
    };
    const auto classic_at = [&](RowCount i) {
        std::string s = nothing ? empty_list_row(i, home_leaf) : blank_row();
        std::optional<Glyph> leftchar;
        bool stippled = false;
        const RowIndex k = entry_at(i);
        if (k < end) {
            if (!second.empty() && i == second_at) {
                s.replace(1, second.size(), second);
            } else {
                s = display_name(entries[k], recents ? false : cores, look);
            }

            if (i.empty() && k != RowIndex{})
                leftchar = Glyph::ArrowUp;
            if (i + kOneRow == height && k + kOneRow < end)
                leftchar = Glyph::ArrowDown;
            stippled = recents && entries[k].stippled;
        }
        return classic_row(
            osd_row_at(i),
            s,
            {.inverted = (nothing && i.empty()) || (k < end && k == selected),
             .stippled = stippled,
             .leftchar = leftchar,
             .arrow = OsdRenderer::kArrowNone}
        );
    };

    if (selected < end && selected >= first && selected - first < height) {
        if (const auto line = scroll_line_())
            out.scrolled = scrolled_name(*line, osd_row_at(selected - first), now(at) - redrawn_);
    }

    for (const RowIndex row : hd_rows) {
        const BrowserEntry& e = entries[row];
        PageRow r;
        r.has_hd = true;
        (void)r.hd.label.assign(
            infra::utf8_prefix(hd_entry_label(e, cores, look), decltype(r.hd.label)::kCapacity)
        );
        r.hd.kind = e.is_dir() ? app::hd::PageDescription::RowKind::Submenu
                               : app::hd::PageDescription::RowKind::Action;
        r.hd.icon = icon_of(e);
        r.hd.enabled = !e.stippled;
        r.hd.selected = row == selected;

        if (!e.is_dir() && !e.datecode.empty() && !look.hide_datecode)
            (void)r.hd.value.assign(hd_date_value(e.datecode));
        if (const auto i = line_of(row))
            r.classic = classic_at(*i);
        if (!out.push(r))
            break;
    }

    if (!recents && !has_pickable_()) {
        PageRow r;
        r.has_hd = true;
        (void)r.hd.label.assign(
            infra::utf8_prefix(empty_state_text(session()), decltype(r.hd.label)::kCapacity)
        );
        r.hd.kind = app::hd::PageDescription::RowKind::Action;
        r.hd.enabled = false;
        (void)out.push(r);
    }

    if (selected < end && !entries[selected].is_up() && !entries[selected].is_recent()) {
        const std::string full = hd_entry_label(entries[selected], recents ? false : cores, look);
        if (infra::ByteCount::of(full.size()) > kHelpNameFloor)
            (void)out.page.help.assign(
                infra::utf8_prefix(full, decltype(out.page.help)::kCapacity)
            );
    }

    for (const RowIndex line : rows(height)) {
        const RowIndex k = entry_at(line.before());
        const bool is_second = !second.empty() && line.before() == second_at;
        if (k < end && hd_rows.contains(k) && !is_second)
            continue;
        PageRow r;
        r.classic = classic_at(line.before());
        if (!out.push(r))
            break;
    }
    return true;
}

std::string_view BrowserPage::recents_title_() const noexcept {
    return session_.request().scan.cores_only ? "Recent Cores" : "Recent Files";
}

void BrowserPage::walk_clearing_(PageWalk& out) const {
    const proto::OsdRow middle = osd_row_at(CentreIn{height_}.middle());
    for (const RowIndex line : rows(height_)) {
        const proto::OsdRow row = osd_row_at(line.before());
        PageRow r;
        r.classic = classic_row(
            row,
            row == middle ? kClearingRow : std::string_view{},
            {.arrow = OsdRenderer::kArrowNone}
        );
        if (row == middle) {
            r.has_hd = true;
            r.hd.kind = app::hd::PageDescription::RowKind::Text;
            (void)r.hd.label.assign(infra::trim_start_matches(kClearingRow, " "));
        }
        if (!out.push(r))
            break;
    }
}

std::string_view BrowserPage::second_line_() const {
    if (tree_ != OsdTree::Classic || !browse_expand_ || key_held_ || session_.recents_active())
        return {};
    const auto e = session_.view().selected();
    if (!e)
        return {};
    return second_line_of(*e, session_.request().scan.cores_only, look_());
}

void BrowserPage::reprint_(const UiEvent& ev, PageCall& at) noexcept {
    redrawn_ = now(at.view());
    key_held_ = ev.repeat_depth > 1;
}

void BrowserPage::make_room_() {
    const Viewport& view = session_.view().viewport();
    if (view.selected - view.first + kOneRow != height_ || second_line_().empty())
        return;
    session_.view().scroll_down();
}

std::optional<ScrollLine> BrowserPage::scroll_line_() const {
    const RowSpan<const BrowserEntry> entries{session_.entries()};
    const RowIndex selected = session_.view().viewport().selected;
    if (!(selected < row_after(entries.size())))
        return std::nullopt;
    const BrowserEntry& e = entries[selected];
    constexpr proto::OsdColCount kRecentColumns{30};
    std::optional<ScrollLine> line;
    if (session_.recents_active()) {

        if (!e.stippled)
            line = ScrollLine{.head = " ", .name = e.altname, .max_len = kRecentColumns};
    } else {
        line = browse_line(e, session_.request().scan.cores_only, look_(), browse_expand_);
    }
    return line && scrolls(*line) ? line : std::nullopt;
}

bool BrowserPage::has_pickable_() const noexcept {
    for (const BrowserEntry& e : session_.entries())
        if (!e.is_up() && !e.is_recent())
            return true;
    return false;
}

bool BrowserPage::back_is_idle(const PageView&) const {
    TASTY_SEAT_BODY(BrowserPage);
    const BrowserPolicy& policy = session_.request().policy;
    return !session_.recents_active()
        && session_.filter().empty()
        && !policy.eject_on_backspace
        && !policy.clear_on_backspace;
}

std::optional<Transition> BrowserPage::on_answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(BrowserPage);
    return clear_.answer(answer, at);
}

Transition BrowserPage::handle(const UiEvent& ev, PageCall& at) {
    TASTY_SEAT_BODY(BrowserPage);

    if (tree_ == OsdTree::Classic && svc::EvdevCode::of(ev.raw) == svc::EvdevCode{KEY_F2}) {
        redrawn_ = now(at.view());
        key_held_ = true;
        hide_datecode_ = at.ctx.menu.hide_datecode;
        return Transition{};
    }

    if (ev.raw.is_release() && !session_.recents_active())
        reprint_(ev, at);
    const Transition t = on_key_(ev, at);
    make_room_();
    return t;
}

Transition BrowserPage::on_key_(const UiEvent& ev, PageCall& at) {
    if (session_.recents_active())
        return handle_recents(ev, at);

    if (ev.buttons.intersects({UiEvent::Menu})) {
        return asked_() ? tell_(BrowseAnswer::Verb::Cancel) : Transition::pop();
    }

    if (ev.buttons.intersects({UiEvent::Back})) {
        const BrowserPolicy& policy = session_.request().policy;
        if (session_.filter().empty() && (policy.eject_on_backspace || policy.clear_on_backspace)) {
            if (policy.eject_on_backspace && asked_())
                return tell_(BrowseAnswer::Verb::Eject);
            if (policy.clear_on_backspace && asked_())
                return tell_(BrowseAnswer::Verb::Clear);
            refusals_.add();
            return Transition{};
        }
        reprint_(ev, at);
        session_.clear_filter();
        session_.note_navigation();
        (void)session_.rescan(*at.ctx.storage);
        return Transition{};
    }

    if (ev.buttons.intersects({UiEvent::Recent})) {
        const Transition t = open_recents_list(at);
        if (session_.recents_active())
            reprint_(ev, at);
        return t;
    }

    if (tree_ == OsdTree::Classic
        && session_.entries().empty()
        && !ev.buttons.intersects({UiEvent::Select}))
        return Transition{};

    if (KeyDecoder::is_make(ev.raw, svc::EvdevCode{KEY_HOME})) {
        reprint_(ev, at);
        session_.note_navigation();
        (void)session_.rescan(*at.ctx.storage);
        return Transition{};
    }
    if (KeyDecoder::is_make(ev.raw, svc::EvdevCode{KEY_TAB})) {

        reprint_(ev, at);
        session_.note_navigation();
        (void)session_.rescan(*at.ctx.storage);
        const auto e = session_.view().selected();

        if (e && e->is_recent() && session_.entries().size() > 1 && session_.entries()[1].is_up()) {
            session_.view().select(RowIndex{} + kOneRow);
            return select_current(at);
        }
        if (e && e->is_up())
            return select_current(at);
        return Transition{};
    }
    if (navigate_(ev)) {
        reprint_(ev, at);
        session_.note_navigation();
        return Transition{};
    }

    if (ev.buttons.intersects({UiEvent::Plus})) {
        reprint_(ev, at);
        session_.next_group();
        return Transition{};
    }
    if (ev.buttons.intersects({UiEvent::Minus})) {
        reprint_(ev, at);
        session_.prev_group();
        return Transition{};
    }

    if (ev.buttons.intersects({UiEvent::Select})) {
        reprint_(ev, at);
        return select_current(at);
    }

    if (const char c = browser_ascii_key(ev.raw); c != 0) {
        reprint_(ev, at);
        session_.type_ahead(c, now(at.view()), *at.ctx.storage);
    }
    return Transition{};
}

Transition BrowserPage::open_recents_list(PageCall& at) {
    const BrowserSession::Request& req = session_.request();
    if (!at.ctx.recents || !req.recents.has_value()) {
        refusals_.add();
        return Transition{};
    }
    auto rows = at.ctx.recents->shown(req.recents_core, *req.recents);
    if (rows.empty())
        return Transition{};
    std::vector<BrowserEntry> mapped;
    mapped.reserve(rows.size());
    for (app::recents::RecentsStore::ShownEntry& shown : rows) {
        app::recents::RecentsStore::Entry& r = shown.entry;

        const bool folder = !shown.exists
            && req.scan.archive_browse
            && at.ctx.storage->dir_exists(app::recents::RecentsStore::join(r.dir, r.name));
        BrowserEntry e;
        e.dir = static_cast<std::string&&>(r.dir);
        e.name = static_cast<std::string&&>(r.name);
        e.altname = static_cast<std::string&&>(r.label);
        e.kind = EntryKind::File;
        e.stippled = !shown.exists && !folder;
        mapped.push_back(static_cast<BrowserEntry&&>(e));
    }
    session_.enter_recents(static_cast<std::vector<BrowserEntry>&&>(mapped));
    return Transition{};
}

Transition BrowserPage::leave_recents_(PageCall& at) {
    const bool closes = tree_ == OsdTree::Classic && !front_end_;
    if (closes || session_.request().recents_first) {
        return asked_() ? tell_(BrowseAnswer::Verb::Cancel) : Transition::pop();
    }
    (void)session_.exit_recents(*at.ctx.storage);
    return Transition{};
}

Transition BrowserPage::handle_recents(const UiEvent& ev, PageCall& at) {
    if (clear_.answered())
        return Transition{};
    const BrowserSession::Request& req = session_.request();

    if (ev.buttons.intersects({UiEvent::Menu | UiEvent::Recent})) {
        reprint_(ev, at);
        return leave_recents_(at);
    }
    if (ev.buttons.intersects({UiEvent::Back})) {
        return clear_.ask(
            {.core = req.recents_core,
             .id = req.recents.value_or(app::recents::RecentsStore::ListId::cores()),
             .title = recents_title_()},
            tree_,
            at
        );
    }
    if (KeyDecoder::is_make(ev.raw, svc::EvdevCode{KEY_HOME})) {
        reprint_(ev, at);
        session_.view().select(RowIndex{});
        return Transition{};
    }
    if (navigate_(ev)) {
        reprint_(ev, at);
        return Transition{};
    }
    if (ev.buttons.intersects({UiEvent::Select})) {
        reprint_(ev, at);
        const auto e = session_.view().selected();

        if (!e || e->stippled) {
            refusals_.add();
            return Transition{};
        }
        std::string full = session_.selected_full_path();
        return asked_() ? tell_picked_(*e, std::move(full)) : Transition::pop();
    }
    return Transition{};
}

bool BrowserPage::navigate_(const UiEvent& ev) {
    if (KeyDecoder::is_make(ev.raw, svc::EvdevCode{KEY_END})) {
        session_.view().end();
        return true;
    }
    if (ev.buttons.intersects({UiEvent::Left})
        || KeyDecoder::is_make(ev.raw, svc::EvdevCode{KEY_PAGEUP})) {
        page_(PageDir::Back);
        return true;
    }
    if (ev.buttons.intersects({UiEvent::Right})
        || KeyDecoder::is_make(ev.raw, svc::EvdevCode{KEY_PAGEDOWN})) {
        page_(PageDir::Forward);
        return true;
    }
    if (ev.buttons.intersects({UiEvent::Down})) {
        session_.view().next();
        return true;
    }
    if (ev.buttons.intersects({UiEvent::Up})) {
        session_.view().prev();
        return true;
    }
    return false;
}

void BrowserPage::page_(PageDir dir) {
    ListView<BrowserEntry>& view = session_.view();
    const bool back = dir == PageDir::Back;
    if (tree_ != OsdTree::Classic || session_.recents_active()) {
        if (back)
            return view.prev_page();
        return view.next_page();
    }
    RowCount step = height_;
    const RowIndex cursor = view.viewport().selected;
    const RowSpan<const BrowserEntry> entries{session_.entries()};
    if (browse_expand_
        && step > kOneRow
        && !entries.size().empty()
        && !(back && cursor.before() < step)) {
        const BrowserEntry& e = entries[back ? cursor - step : cursor];
        if (!second_line_of(e, session_.request().scan.cores_only, look_()).empty())
            step = step - kOneRow;
    }
    if (back)
        return view.prev_page(step);
    view.next_page(step);
}

Transition BrowserPage::select_current(PageCall& at) {
    const auto e = session_.view().selected();
    if (!e) {
        refusals_.add();
        return Transition{};
    }

    if (e->is_recent())
        return open_recents_list(at);

    if (e->is_dir()) {

        if (session_.request().cd_descend && !e->is_up()) {
            std::string child = session_.path();
            if (!child.empty())
                child.push_back('/');
            child.append(e->name);
            if (std::optional<std::string> lone = session_.lone_file_in(child, *at.ctx.storage)) {
                BrowserEntry picked;
                picked.name = std::move(*lone);
                picked.altname = picked.name;
                picked.kind = EntryKind::File;
                child.push_back('/');
                child.append(picked.name);
                return asked_() ? tell_picked_(std::move(picked), std::move(child))
                                : Transition::pop();
            }
        }
        (void)session_.change_dir(e->name, *at.ctx.storage);
        return Transition{};
    }

    std::string full = session_.selected_full_path();
    return asked_() ? tell_picked_(picked_(*e), std::move(full)) : Transition::pop();
}

bool BrowserPage::asked_() const noexcept {
    return static_cast<bool>(session_.request().ask);
}

Transition BrowserPage::tell_(BrowseAnswer::Verb verb) {
    told_clear_ = verb == BrowseAnswer::Verb::Clear;
    answer_ = BrowseAnswer{.ask = session_.request().ask, .verb = verb};
    return Transition{};
}

Transition BrowserPage::tell_picked_(BrowserEntry entry, std::string path) {
    (void)tell_(BrowseAnswer::Verb::Picked);
    answer_->entry = std::move(entry);
    answer_->path = std::move(path);
    return Transition{};
}

std::optional<PopupAnswer> BrowserPage::take_answer() {
    TASTY_SEAT_BODY(BrowserPage);
    if (!answer_)
        return std::nullopt;
    return PopupAnswer{.arm = *std::exchange(answer_, std::nullopt)};
}

void BrowserPage::on_answered(const Transition& said) {
    TASTY_SEAT_BODY(BrowserPage);
    if (told_clear_ && said.kind() == Transition::Kind::Stay)
        refusals_.add();
    told_clear_ = false;
}

BrowserEntry BrowserPage::picked_(const BrowserEntry& e) const {
    constexpr std::size_t kExtChars = 4;
    BrowserEntry out = e;
    if (!session_.request().scan.cores_only)
        return out;
    std::string label = hd_entry_label(e, true, look_());
    if (label.size() >= kExtChars && label[label.size() - kExtChars] == '.')
        label.resize(label.size() - kExtChars);
    label.resize(std::min(label.size(), label.find("_20")));
    out.altname = static_cast<std::string&&>(label);
    return out;
}

os::RawMonotonicClock::time_point BrowserPage::now(const PageView& at) const noexcept {
    return at.ctx.clock ? at.ctx.clock->now() : os::RawMonotonicClock::time_point{};
}

}
