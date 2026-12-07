// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/video_proc_page.h"

#include <array>
#include <optional>
#include <string>
#include <utility>

#include "app/video_filter_desk.h"
#include "infra/message_sum.h"
#include "svc/filter_files.h"
#include "ui/browser_launch.h"
#include "ui/browser_session.h"
#include "ui/draw_classic.h"
#include "ui/options_keys.h"
#include "ui/page_context.h"
#include "ui/page_walk.h"
#include "ui/ui_event.h"

namespace mister::ui {

namespace {

using Item = VideoProcPage::Item;
using Desk = app::VideoFilterDesk;
using HdRow = app::hd::PageDescription::Row;
using VFilter = Desk::VFilter;
using MaskMode = Desk::MaskMode;

enum class Role : std::uint8_t {
    Preset,
    SlotMode,
    SlotFile,
    Gamma,
    GammaFile,
    Mask,
    MaskFile,
    Reset,
    Back,
    AudioEnable,
    AudioFile
};

struct ItemRow {
    Item kind;
    Role role;
    std::optional<VFilter> slot{};
    std::optional<RowIndex> line{};
    std::string_view classic{};

    std::string_view classic_off{};
    std::string_view off_value{};
    std::string_view hd_label{};
    bool steps = false;
};

constexpr std::string_view kFromFile = "From file";

constexpr auto kItems = std::to_array<ItemRow>({
    {.kind = Item::Preset,
     .role = Role::Preset,
     .line = RowIndex{0},
     .classic = " Load preset",
     .hd_label = "Load preset"},
    {.kind = Item::HorzMode,
     .role = Role::SlotMode,
     .slot = VFilter::Horz,
     .line = RowIndex{2},
     .classic = " Horz filter: ",
     .classic_off = " Video filter: ",
     .off_value = "NearNeighbour",
     .hd_label = "Horz filter",
     .steps = true},
    {.kind = Item::HorzFile,
     .role = Role::SlotFile,
     .slot = VFilter::Horz,
     .line = RowIndex{3},
     .hd_label = "Horz filter file",
     .steps = true},
    {.kind = Item::VertMode,
     .role = Role::SlotMode,
     .slot = VFilter::Vert,
     .line = RowIndex{5},
     .classic = " Vert filter: ",
     .off_value = "Same as Horz",
     .hd_label = "Vert filter",
     .steps = true},
    {.kind = Item::VertFile,
     .role = Role::SlotFile,
     .slot = VFilter::Vert,
     .line = RowIndex{6},
     .hd_label = "Vert filter file",
     .steps = true},
    {.kind = Item::ScanMode,
     .role = Role::SlotMode,
     .slot = VFilter::Scanlines,
     .line = RowIndex{8},
     .classic = " Scan filter: ",
     .off_value = "Same as Vert",
     .hd_label = "Scan filter",
     .steps = true},
    {.kind = Item::ScanFile,
     .role = Role::SlotFile,
     .slot = VFilter::Scanlines,
     .line = RowIndex{9},
     .hd_label = "Scan filter file",
     .steps = true},
    {.kind = Item::IntlMode,
     .role = Role::SlotMode,
     .slot = VFilter::Ilace,
     .line = RowIndex{11},
     .classic = " Intl filter: ",
     .off_value = "Same as Horz",
     .hd_label = "Intl filter",
     .steps = true},
    {.kind = Item::IntlFile,
     .role = Role::SlotFile,
     .slot = VFilter::Ilace,
     .line = RowIndex{12},
     .hd_label = "Intl filter file",
     .steps = true},
    {.kind = Item::Gamma,
     .role = Role::Gamma,
     .line = RowIndex{14},
     .classic = " Gamma correction - ",
     .hd_label = "Gamma correction",
     .steps = true},
    {.kind = Item::GammaFile,
     .role = Role::GammaFile,
     .line = RowIndex{15},
     .hd_label = "Gamma curve",
     .steps = true},
    {.kind = Item::Mask,
     .role = Role::Mask,
     .line = RowIndex{17},
     .classic = " Shadow Mask - ",
     .hd_label = "Shadow mask",
     .steps = true},
    {.kind = Item::MaskFile,
     .role = Role::MaskFile,
     .line = RowIndex{18},
     .hd_label = "Shadow mask file",
     .steps = true},
    {.kind = Item::Reset,
     .role = Role::Reset,
     .line = RowIndex{20},
     .classic = " Reset to Defaults",
     .hd_label = "Reset to defaults"},

    {.kind = Item::Back,
     .role = Role::Back,
     .line = RowIndex{22},
     .classic = "            back",
     .hd_label = "Back"},
    {.kind = Item::AudioEnable, .role = Role::AudioEnable},
    {.kind = Item::AudioFile, .role = Role::AudioFile},
});

static_assert(infra::rows_are_ordinal(kItems), "every Item names its row, in enumerator order");

[[nodiscard]] constexpr const ItemRow& row_of(Item item) noexcept {
    return kItems[infra::ordinal(item)];
}

[[nodiscard]] std::optional<Item> item_at_line(RowIndex line) noexcept {
    for (const ItemRow& r : kItems) {
        if (r.line == line)
            return r.kind;
    }
    return std::nullopt;
}

[[nodiscard]] Desk::FilterDir dir_of(Role role) noexcept {
    switch (role) {
        case Role::SlotFile:
            return Desk::FilterDir::Video;
        case Role::GammaFile:
            return Desk::FilterDir::Gamma;
        case Role::MaskFile:
            return Desk::FilterDir::ShadowMask;
        case Role::Preset:
        case Role::SlotMode:
        case Role::Gamma:
        case Role::Mask:
        case Role::Reset:
        case Role::Back:
        case Role::AudioEnable:
        case Role::AudioFile:
            break;
    }
    return Desk::FilterDir::Preset;
}

[[nodiscard]] constexpr svc::FileStep file_step(CycleDir dir) noexcept {
    return dir == CycleDir::Next ? svc::FileStep::Next : svc::FileStep::Prev;
}

[[nodiscard]] std::optional<AudioFilterRows::Row> audio_row(Role role) noexcept {
    if (role == Role::AudioEnable)
        return AudioFilterRows::Row::Enable;
    if (role == Role::AudioFile)
        return AudioFilterRows::Row::File;
    return std::nullopt;
}

}

void VideoProcPage::on_enter(PageContext& ctx) {
    TASTY_SEAT_BODY(VideoProcPage);
    desk_ref_ = ctx.filters;
    browser_ = ctx.launches.browser;
    audio_.bind(ctx);

    sel_ = Item::Preset;
    first_row_ = RowIndex{};
    track_viewport_();
}

infra::OptRef<app::VideoFilterDesk> VideoProcPage::desk_() const noexcept {
    if (!desk_ref_ || !desk_ref_->available())
        return {};
    return desk_ref_;
}

bool VideoProcPage::horz_on_() const noexcept {
    const infra::OptRef<Desk> d = desk_();
    return d && d->slot_mode(VFilter::Horz).enabled();
}

bool VideoProcPage::gamma_on_() const noexcept {
    const infra::OptRef<Desk> d = desk_();
    return d && d->gamma_state() == Desk::GammaState::On;
}

bool VideoProcPage::mask_on_() const noexcept {
    const infra::OptRef<Desk> d = desk_();
    if (!d)
        return false;
    const std::optional<MaskMode> m = d->mask_mode();
    return m && *m != MaskMode::None;
}

VideoProcPage::Order VideoProcPage::order_() const {
    Order o;
    const bool classic = tree_ == OsdTree::Classic;
    const bool audio = !classic && audio_.shown();
    const bool video = classic || desk_().has_value();
    for (const ItemRow& r : kItems) {
        const bool in = classic ? r.line.has_value()
                                : (r.role != Role::Back && (r.line.has_value() ? video : audio));
        if (!in)
            continue;
        o.count.slot_after(o.items) = r.kind;
        o.count += kOneRow;
    }
    return o;
}

RowCount VideoProcPage::item_count() const {
    TASTY_SEAT_BODY(VideoProcPage);
    return order_().count;
}

std::optional<RowIndex> VideoProcPage::ordinal_of(Item item) const {
    TASTY_SEAT_BODY(VideoProcPage);
    const Order o = order_();
    const RowSpan<const Item> view = o.view();
    for (const RowIndex at : rows(o.count)) {
        if (view[at] == item)
            return at;
    }
    return std::nullopt;
}

VideoProcPage::Item VideoProcPage::selected_item() const {
    TASTY_SEAT_BODY(VideoProcPage);
    if (ordinal_of(sel_))
        return sel_;
    const Order o = order_();
    const infra::OptRef<const Item> first = o.view().find(RowIndex{});
    return first ? *first : Item::Preset;
}

RowIndex VideoProcPage::selection() const {
    TASTY_SEAT_BODY(VideoProcPage);
    return ordinal_of(sel_).value_or(RowIndex{});
}

void VideoProcPage::set_selection(RowIndex i) {
    TASTY_SEAT_BODY(VideoProcPage);
    const Order o = order_();
    if (const infra::OptRef<const Item> item = o.view().find(i))
        sel_ = *item;
    track_viewport_();
}

MenuMask VideoProcPage::mask() const {
    TASTY_SEAT_BODY(VideoProcPage);
    return dense_mask(order_().count);
}

infra::Tally VideoProcPage::refusals() const noexcept {
    TASTY_SEAT_BODY(VideoProcPage);
    return refusals_.sum(audio_.refusals());
}

std::string VideoProcPage::item_text_(Item item) const {
    const ItemRow& r = row_of(item);
    const infra::OptRef<Desk> d = desk_();
    switch (r.role) {
        case Role::Preset:
        case Role::Reset:
        case Role::Back:
            return std::string{r.classic};
        case Role::SlotMode: {
            const bool on = d && d->slot_mode(*r.slot).enabled();
            std::string s{on || r.classic_off.empty() ? r.classic : r.classic_off};
            s.append(on ? kFromFile : r.off_value);
            return s;
        }
        case Role::SlotFile:
            return filter_file_row(d ? d->slot_file(*r.slot) : std::string_view{});
        case Role::Gamma:
            return std::string{r.classic}.append(gamma_on_() ? "On" : "Off");
        case Role::GammaFile:
            return filter_file_row(d ? d->gamma_curve() : std::string_view{});
        case Role::Mask:
            return std::string{r.classic}.append(item_value_(item));
        case Role::MaskFile:
            return filter_file_row(d ? d->mask_file() : std::string_view{});
        case Role::AudioEnable:
        case Role::AudioFile:
            return audio_.classic_text(*audio_row(r.role));
    }
    return {};
}

std::string_view VideoProcPage::item_value_(Item item) const {
    const ItemRow& r = row_of(item);
    const infra::OptRef<Desk> d = desk_();
    switch (r.role) {
        case Role::SlotMode:
            return d && d->slot_mode(*r.slot).enabled() ? kFromFile : r.off_value;
        case Role::SlotFile:
            return filter_file_value(d ? d->slot_file(*r.slot) : std::string_view{});
        case Role::Gamma:
            return gamma_on_() ? "On" : "Off";
        case Role::GammaFile:
            return filter_file_value(d ? d->gamma_curve() : std::string_view{});
        case Role::Mask: {

            const std::optional<MaskMode> m = d ? d->mask_mode() : std::optional<MaskMode>{};
            return Desk::mask_label(m.value_or(MaskMode::None));
        }
        case Role::MaskFile:
            return filter_file_value(d ? d->mask_file() : std::string_view{});
        case Role::AudioEnable:
        case Role::AudioFile:
            return audio_.hd_value(*audio_row(r.role));
        case Role::Preset:
        case Role::Reset:
        case Role::Back:
            break;
    }
    return {};
}

bool VideoProcPage::item_stippled_(Item item) const {
    const ItemRow& r = row_of(item);
    if (r.role == Role::Back)
        return false;
    if (const std::optional<AudioFilterRows::Row> a = audio_row(r.role))
        return audio_.stippled(*a);
    const infra::OptRef<Desk> d = desk_();
    if (!d)
        return true;
    const bool dv = d->direct_video();
    const bool horz = horz_on_();
    switch (r.role) {
        case Role::SlotMode:
            return *r.slot == VFilter::Horz ? dv : (dv || !horz);
        case Role::SlotFile: {
            const bool dir = d->dir_present(Desk::FilterDir::Video);
            if (*r.slot == VFilter::Horz)
                return !horz || !dir;
            return !d->slot_mode(*r.slot).enabled() || !horz || !dir || dv;
        }
        case Role::Gamma:
            return d->gamma_state() == Desk::GammaState::Unsupported;
        case Role::GammaFile:
            return !gamma_on_() || !d->dir_present(Desk::FilterDir::Gamma);
        case Role::Mask:
            return !d->mask_mode().has_value();
        case Role::MaskFile:
            return !mask_on_() || !d->dir_present(Desk::FilterDir::ShadowMask);
        case Role::Preset:
        case Role::Reset:
        case Role::Back:
        case Role::AudioEnable:
        case Role::AudioFile:
            break;
    }
    return false;
}

std::string VideoProcPage::line_text(RowIndex line) const {
    TASTY_SEAT_BODY(VideoProcPage);
    const std::optional<Item> item = item_at_line(line);
    return item ? item_text_(*item) : std::string{};
}

bool VideoProcPage::line_stippled(RowIndex line) const {
    TASTY_SEAT_BODY(VideoProcPage);
    const std::optional<Item> item = item_at_line(line);
    return item && item_stippled_(*item);
}

HdRow VideoProcPage::hd_row(RowIndex at) const {
    TASTY_SEAT_BODY(VideoProcPage);
    HdRow row;
    const Order o = order_();
    const infra::OptRef<const Item> found = o.view().find(at);
    if (!found)
        return row;
    const ItemRow& r = row_of(*found);
    const std::optional<AudioFilterRows::Row> a = audio_row(r.role);
    const bool action = r.role == Role::Preset || r.role == Role::Reset || r.role == Role::Back;
    row.kind = action ? app::hd::PageDescription::RowKind::Action
                      : app::hd::PageDescription::RowKind::Value;
    (void)row.label.assign(a ? audio_.hd_label(*a) : r.hd_label);
    (void)row.value.assign(item_value_(*found));
    row.enabled = !item_stippled_(*found);
    row.steps = a ? AudioFilterRows::hd_steps(*a) : r.steps;
    row.selected = *found == selected_item();
    return row;
}

std::optional<Glyph> VideoProcPage::leftchar_of_(proto::OsdRow row) const noexcept {
    if (row == proto::OsdRow{} && first_row_ != RowIndex{})
        return Glyph::ArrowUp;
    if (row == last_osd_row(osd_height()))
        return Glyph::ArrowDown;
    return std::nullopt;
}

void VideoProcPage::track_viewport_() noexcept {
    const RowCount rows = osd_height();
    if (rows.empty())
        return;
    if (kClassicLines <= rows) {
        first_row_ = RowIndex{};
        return;
    }
    const Item item = selected_item();

    if (item == Item::Preset)
        first_row_ = RowIndex{};
    const std::optional<RowIndex> line = row_of(item).line;
    if (!line)
        return;
    if (*line < first_row_) {
        first_row_ = *line;
    } else if (*line >= first_row_ + rows) {
        first_row_ = *line - rows + kOneRow;
    }
}

bool VideoProcPage::walk(PageWalk& out) const {
    TASTY_SEAT_BODY(VideoProcPage);
    (void)out.page.title.assign("Video Processing");
    out.title_arrow = OsdRenderer::kArrowNone;
    const RowCount rows = osd_height();
    if (rows.empty())
        return false;

    const Order o = order_();
    const RowSpan<const Item> items = o.view();
    const Item sel = selected_item();
    const app::hd::HdWindow win = out.window(selection(), o.count);
    const RowRange window = ui::rows(win.start, win.len);
    const RowIndex end_line = row_after(kClassicLines);

    const auto physical = [&](std::optional<RowIndex> line) -> std::optional<proto::OsdRow> {
        if (!line || *line < first_row_ || *line >= end_line)
            return std::nullopt;
        if (*line - first_row_ >= rows)
            return std::nullopt;
        return osd_row_at(*line - first_row_);
    };
    const auto classic = [&](proto::OsdRow row, RowIndex line) {
        const std::optional<Item> item = item_at_line(line);
        return classic_row(
            row,
            line_text(line),
            {.inverted = item && *item == sel,
             .stippled = item && item_stippled_(*item),
             .leftchar = leftchar_of_(row),
             .arrow = OsdRenderer::kArrowNone}
        );
    };

    for (const RowIndex at : ui::rows(o.count)) {
        if (!window.contains(at))
            continue;
        PageRow r;
        r.has_hd = true;
        r.hd = hd_row(at);
        const std::optional<RowIndex> line = row_of(items[at]).line;
        if (const std::optional<proto::OsdRow> row = physical(line))
            r.classic = classic(*row, *line);
        if (!out.push(r))
            return true;
    }

    for (const RowIndex at : ui::rows(rows)) {
        const RowIndex line = first_row_ + at.before();
        const std::optional<Item> item = item_at_line(line);
        if (item) {
            const std::optional<RowIndex> ordinal = ordinal_of(*item);
            if (ordinal && window.contains(*ordinal))
                continue;
        }
        PageRow r;
        r.has_hd = false;
        r.classic = classic(osd_row_at(at.before()), line);
        if (!out.push(r))
            break;
    }
    return true;
}

Transition VideoProcPage::handle(const UiEvent& ev) {
    TASTY_SEAT_BODY(VideoProcPage);
    const OptionsKeys keys = OptionsKeys::of(ev);
    if (keys.menu || keys.left)
        return Transition::pop();
    const Item item = selected_item();

    if ((keys.select || keys.recent) && item == Item::Preset)
        return open_picker_(item);
    if (keys.plus || keys.minus) {
        step_(item, keys.plus ? CycleDir::Next : CycleDir::Back);
        return Transition{};
    }
    if (keys.select)
        return select_(item);
    return Transition{};
}

Transition VideoProcPage::select_(Item item) {
    const ItemRow& r = row_of(item);
    if (r.role == Role::Back)
        return Transition::pop();
    if (const std::optional<AudioFilterRows::Row> a = audio_row(r.role))
        return audio_.select(*a);
    const infra::OptRef<Desk> d = desk_();
    if (!d)
        return Transition{};
    const bool horz = horz_on_();
    switch (r.role) {
        case Role::Preset:
            return open_picker_(item);
        case Role::SlotMode:
        case Role::Gamma:
            toggle_(item);
            return Transition{};
        case Role::SlotFile:
            return horz ? open_picker_(item) : Transition{};
        case Role::GammaFile:
            return gamma_on_() ? open_picker_(item) : Transition{};
        case Role::Mask:
            if (d->mask_mode())
                d->step_mask_mode(svc::FileStep::Next);
            return Transition{};
        case Role::MaskFile:
            return mask_on_() ? open_picker_(item) : Transition{};
        case Role::Reset:
            d->reset_to_defaults();
            return Transition{};
        case Role::Back:
        case Role::AudioEnable:
        case Role::AudioFile:
            break;
    }
    return Transition{};
}

void VideoProcPage::toggle_(Item item) {
    const ItemRow& r = row_of(item);
    const infra::OptRef<Desk> d = desk_();
    if (!d)
        return;
    if (r.role == Role::SlotMode) {
        if (!d->direct_video() && (*r.slot == VFilter::Horz || horz_on_()))
            d->toggle_slot(*r.slot);
    } else if (r.role == Role::Gamma) {
        if (d->gamma_state() != Desk::GammaState::Unsupported)
            d->toggle_gamma();
    }
}

void VideoProcPage::step_(Item item, CycleDir dir) {
    const ItemRow& r = row_of(item);
    if (const std::optional<AudioFilterRows::Row> a = audio_row(r.role)) {
        audio_.step(*a, dir, tree_);
        return;
    }
    const infra::OptRef<Desk> d = desk_();
    if (!d)
        return;
    switch (r.role) {
        case Role::SlotMode:
        case Role::Gamma:
            if (tree_ == OsdTree::Hd)
                toggle_(item);
            return;
        case Role::SlotFile:
            if (horz_on_() && d->slot_mode(*r.slot).enabled())
                d->step_slot_file(*r.slot, file_step(dir));
            return;
        case Role::GammaFile:
            if (gamma_on_())
                d->step_gamma_curve(file_step(dir));
            return;
        case Role::Mask:
            if (d->mask_mode())
                d->step_mask_mode(file_step(dir));
            return;
        case Role::MaskFile:
            if (mask_on_())
                d->step_mask_file(file_step(dir));
            return;
        case Role::Preset:
        case Role::Reset:
        case Role::Back:
        case Role::AudioEnable:
        case Role::AudioFile:
            return;
    }
}

Transition VideoProcPage::open_picker_(Item item) {
    const infra::OptRef<Desk> d = desk_();
    if (!d)
        return Transition{};
    if (!browser_) {
        refusals_.add();
        return Transition{};
    }
    const ItemRow& r = row_of(item);
    BrowserSession::Request req;
    switch (r.role) {
        case Role::Preset: {

            req.start_path = d->preset_picker_start();
            req.extensions = "INI";
            break;
        }
        case Role::SlotFile:
            req.start_path = d->picker_start(dir_of(r.role), d->slot_file(*r.slot));
            break;
        case Role::GammaFile:
            req.start_path = d->picker_start(dir_of(r.role), d->gamma_curve());
            break;
        case Role::MaskFile:
            req.start_path = d->picker_start(dir_of(r.role), d->mask_file());
            break;
        case Role::SlotMode:
        case Role::Gamma:
        case Role::Mask:
        case Role::Reset:
        case Role::Back:
        case Role::AudioEnable:
        case Role::AudioFile:
            refusals_.add();
            return Transition{};
    }
    req.scan.include_dirs = true;
    req.policy.text_defaults = true;
    req.host = infra::opt_ref_of(static_cast<IBrowserHost*>(this));
    picking_ = item;
    return browser_->open(PageId::Browser, std::move(req));
}

Transition VideoProcPage::on_picked(const BrowserEntry&, std::string_view path) {
    TASTY_SEAT_BODY(VideoProcPage);
    const infra::OptRef<Desk> d = desk_();
    if (!d) {
        refusals_.add();
        return Transition::pop();
    }
    const ItemRow& r = row_of(picking_);
    switch (r.role) {
        case Role::Preset:
            d->load_preset(path);
            break;
        case Role::SlotFile:
            d->set_slot_file(*r.slot, Desk::files_of(dir_of(r.role)).strip(path));
            break;
        case Role::GammaFile:
            d->set_gamma_curve(Desk::files_of(dir_of(r.role)).strip(path));
            break;
        case Role::MaskFile:
            d->set_mask_file(Desk::files_of(dir_of(r.role)).strip(path));
            break;
        case Role::SlotMode:
        case Role::Gamma:
        case Role::Mask:
        case Role::Reset:
        case Role::Back:
        case Role::AudioEnable:
        case Role::AudioFile:
            refusals_.add();
            break;
    }
    return Transition::pop();
}

Transition VideoProcPage::on_cancel() {
    TASTY_SEAT_BODY(VideoProcPage);
    return Transition::pop();
}

}
