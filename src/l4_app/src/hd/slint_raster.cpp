// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/hd/slint_raster.h"

#include "infra/decimal_text.h"
#include "infra/fixed_str.h"
#include "infra/error.h"
#include "infra/opt_ref.h"
#include "infra/persist.h"

#include <algorithm>
#include <array>
#include <cstdint>
#include <memory>
#include <optional>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

#include "app/hd/hd_badge_view.h"
#include "app/hd/hd_captions.h"
#include "app/hd/hd_crumb.h"
#include "app/hd/hd_help.h"
#include "app/hd/hd_metrics.h"
#include "app/hd/hd_panel_plan.h"
#include "app/hd/hd_status_slots.h"
#include "app/hd/hd_theme.h"
#include "app/hd/slint_ordinals.h"
#include "infra/seat.h"

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wall"
#pragma GCC diagnostic ignored "-Wextra"
#pragma GCC diagnostic ignored "-Wconversion"
#pragma GCC diagnostic ignored "-Wsign-conversion"
#pragma GCC diagnostic ignored "-Wold-style-cast"
#pragma GCC diagnostic ignored "-Wshadow"
#pragma GCC diagnostic ignored "-Wdouble-promotion"
#endif
#include <slint-platform.h>
#include <slint.h>
#include "hd_menu.h"
#include "infra/prelude.h"
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#endif

namespace mister::app::hd {
namespace {

namespace slint_plat = slint::platform;

struct Adapter : slint_plat::WindowAdapter {
    slint_plat::SoftwareRenderer renderer_;
    slint::PhysicalSize size_;

    Adapter(slint_plat::SoftwareRenderer::RepaintBufferType type, slint::PhysicalSize size)
        : renderer_(type),
          size_(size) {}

    slint_plat::AbstractRenderer& renderer() override { return renderer_; }

    slint::PhysicalSize size() override { return size_; }
};

struct Plat : slint_plat::Platform {
    infra::OptRef<Adapter> adapter{};
    slint_plat::SoftwareRenderer::RepaintBufferType
        type = slint_plat::SoftwareRenderer::RepaintBufferType::ReusedBuffer;
    slint::PhysicalSize size{};

    std::unique_ptr<slint_plat::WindowAdapter> create_window_adapter() override {
        auto made = std::make_unique<Adapter>(type, size);
        adapter = infra::opt_ref_of(made.get());
        return made;
    }
};

Plat*& shared_platform() {
    thread_local Plat* held TASTY_PERSIST(proc, hdosd_slint_platform){nullptr};
    return held;
}

[[nodiscard]] slint::Color color_of(Rgb888 rgb) {
    const auto [r, g, b] = rgb.channels();
    return slint::Color::from_argb_uint8(255, r, g, b);
}

[[nodiscard]] ::RowKind slint_kind(PageDescription::RowKind kind) noexcept {
    switch (kind) {
        case PageDescription::RowKind::Action:
            return ::RowKind::Action;
        case PageDescription::RowKind::Submenu:
            return ::RowKind::Submenu;
        case PageDescription::RowKind::Value:
            return ::RowKind::Value;
        case PageDescription::RowKind::Separator:
            return ::RowKind::Separator;
        case PageDescription::RowKind::Text:
            return ::RowKind::Text;
        case PageDescription::RowKind::Bar:
            return ::RowKind::Bar;
        case PageDescription::RowKind::Toggle:
            return ::RowKind::Toggle;
        case PageDescription::RowKind::Header:
            return ::RowKind::Header;
        case PageDescription::RowKind::ReadOut:
            return ::RowKind::ReadOut;
    }
    std::unreachable();
}

[[nodiscard]] ::IconId slint_icon(IconId icon) noexcept {
    switch (icon) {
        case IconId::None:
            return ::IconId::None;
        case IconId::Folder:
            return ::IconId::Folder;
        case IconId::Archive:
            return ::IconId::Archive;
        case IconId::Up:
            return ::IconId::Up;
        case IconId::Recent:
            return ::IconId::Recent;
        case IconId::Cores:
            return ::IconId::Cores;
        case IconId::Bluetooth:
            return ::IconId::Bluetooth;
        case IconId::Settings:
            return ::IconId::Settings;
        case IconId::Picture:
            return ::IconId::Picture;
        case IconId::Sound:
            return ::IconId::Sound;
        case IconId::SoundMuted:
            return ::IconId::SoundMuted;
        case IconId::Controller:
            return ::IconId::Controller;
        case IconId::Network:
            return ::IconId::Network;
        case IconId::Storage:
            return ::IconId::Storage;
        case IconId::MenuPanel:
            return ::IconId::MenuPanel;
        case IconId::System:
            return ::IconId::System;
        case IconId::Status:
            return ::IconId::Status;
        case IconId::Search:
            return ::IconId::Search;
        case IconId::Changes:
            return ::IconId::Changes;
        case IconId::Warning:
            return ::IconId::Warning;
        case IconId::MarkChanged:
            return ::IconId::MarkChanged;
        case IconId::MarkThisCore:
            return ::IconId::MarkThisCore;
        case IconId::MarkOverridden:
            return ::IconId::MarkOverridden;
        case IconId::MarkNextCore:
            return ::IconId::MarkNextCore;
        case IconId::MarkReboot:
            return ::IconId::MarkReboot;
        case IconId::MarkNotImplemented:
            return ::IconId::MarkNotImplemented;
        case IconId::MarkNotSaved:
            return ::IconId::MarkNotSaved;
        case IconId::MarkUnsaved:
            return ::IconId::MarkUnsaved;
        case IconId::NetWired:
            return ::IconId::NetWired;
        case IconId::NetNone:
            return ::IconId::NetNone;
        case IconId::WifiBars0:
            return ::IconId::WifiBars0;
        case IconId::WifiBars1:
            return ::IconId::WifiBars1;
        case IconId::WifiBars2:
            return ::IconId::WifiBars2;
        case IconId::WifiBars3:
            return ::IconId::WifiBars3;
        case IconId::WifiBars4:
            return ::IconId::WifiBars4;
        case IconId::BtOff:
            return ::IconId::BtOff;
        case IconId::BtConnected:
            return ::IconId::BtConnected;
        case IconId::BtPairing:
            return ::IconId::BtPairing;
        case IconId::RealTime:
            return ::IconId::RealTime;
        case IconId::Saved:
            return ::IconId::Saved;
        case IconId::Profile:
            return ::IconId::Profile;
        case IconId::Sdram:
            return ::IconId::Sdram;
        case IconId::SdCard:
            return ::IconId::SdCard;
        case IconId::UsbDrive:
            return ::IconId::UsbDrive;
        case IconId::NetShare:
            return ::IconId::NetShare;
        case IconId::Lock:
            return ::IconId::Lock;
        case IconId::Clock:
            return ::IconId::Clock;
        case IconId::Services:
            return ::IconId::Services;
        case IconId::Play:
            return ::IconId::Play;
        case IconId::Disc:
            return ::IconId::Disc;
        case IconId::Media:
            return ::IconId::Media;
        case IconId::SaveState:
            return ::IconId::SaveState;
        case IconId::LoadState:
            return ::IconId::LoadState;
        case IconId::Cheat:
            return ::IconId::Cheat;
        case IconId::Reset:
            return ::IconId::Reset;
        case IconId::Home:
            return ::IconId::Home;
        case IconId::CoreOptions:
            return ::IconId::CoreOptions;
        case IconId::Keyboard:
            return ::IconId::Keyboard;
        case IconId::Mouse:
            return ::IconId::Mouse;
        case IconId::Wheel:
            return ::IconId::Wheel;
        case IconId::LightGun:
            return ::IconId::LightGun;
        case IconId::FightStick:
            return ::IconId::FightStick;
        case IconId::Usb:
            return ::IconId::Usb;
        case IconId::Battery0:
            return ::IconId::Battery0;
        case IconId::Battery1:
            return ::IconId::Battery1;
        case IconId::Battery2:
            return ::IconId::Battery2;
        case IconId::Battery3:
            return ::IconId::Battery3;
        case IconId::Battery4:
            return ::IconId::Battery4;
        case IconId::BatteryCharging:
            return ::IconId::BatteryCharging;
        case IconId::BatteryUnknown:
            return ::IconId::BatteryUnknown;
        case IconId::PlayerChip:
            return ::IconId::PlayerChip;
        case IconId::kCount:
            break;
    }
    std::unreachable();
}

[[nodiscard]] ::LoadGauge slint_gauge(PageDescription::Gauge::Kind kind) noexcept {
    switch (kind) {
        case PageDescription::Gauge::Kind::Indeterminate:
            return ::LoadGauge::Indeterminate;
        case PageDescription::Gauge::Kind::Determinate:
            return ::LoadGauge::Determinate;
        case PageDescription::Gauge::Kind::Complete:
            return ::LoadGauge::Complete;
    }
    std::unreachable();
}

[[nodiscard]] ::LoadLook slint_look(HdLoadingStyle style) noexcept {
    switch (style) {
        case HdLoadingStyle::Sweep:
            return ::LoadLook::Sweep;
        case HdLoadingStyle::Pulse:
            return ::LoadLook::Pulse;
        case HdLoadingStyle::Blocks:
            return ::LoadLook::Blocks;
    }
    std::unreachable();
}

[[nodiscard]] ::RowTier slint_tier(RowTier tier) noexcept {
    switch (tier) {
        case RowTier::Place:
            return ::RowTier::Place;
        case RowTier::Verb:
            return ::RowTier::Verb;
        case RowTier::Shelf:
            return ::RowTier::Shelf;
        case RowTier::kCount:
            break;
    }
    std::unreachable();
}

[[nodiscard]] ::HelpGlyphKind slint_glyph(HdHelp::Glyph glyph) noexcept {
    switch (glyph) {
        case HdHelp::Glyph::None:
            return ::HelpGlyphKind::None;
        case HdHelp::Glyph::North:
            return ::HelpGlyphKind::North;
        case HdHelp::Glyph::East:
            return ::HelpGlyphKind::East;
        case HdHelp::Glyph::South:
            return ::HelpGlyphKind::South;
        case HdHelp::Glyph::West:
            return ::HelpGlyphKind::West;
        case HdHelp::Glyph::DpadLr:
            return ::HelpGlyphKind::DpadLr;
    }
    std::unreachable();
}

[[nodiscard]] ::CanvasKind slint_canvas_kind(CanvasModel::Kind kind) noexcept {
    switch (kind) {
        case CanvasModel::Kind::None:
            return ::CanvasKind::None;
        case CanvasModel::Kind::PadPrompt:
            return ::CanvasKind::PadPrompt;
        case CanvasModel::Kind::Tester:
            return ::CanvasKind::Tester;
    }
    std::unreachable();
}

[[nodiscard]] ::PadState pad_state(const CanvasModel& canvas, PadPart part) noexcept {
    if (canvas.held.contains(part))
        return ::PadState::Pressed;
    return canvas.highlight == part ? ::PadState::Lit : ::PadState::Idle;
}

[[nodiscard]] ::PadLights pad_lights(const CanvasModel& c) noexcept {
    ::PadLights out{};
    out.dpad_up = pad_state(c, PadPart::DpadUp);
    out.dpad_down = pad_state(c, PadPart::DpadDown);
    out.dpad_left = pad_state(c, PadPart::DpadLeft);
    out.dpad_right = pad_state(c, PadPart::DpadRight);
    out.south = pad_state(c, PadPart::South);
    out.east = pad_state(c, PadPart::East);
    out.west = pad_state(c, PadPart::West);
    out.north = pad_state(c, PadPart::North);
    out.l1 = pad_state(c, PadPart::L1);
    out.r1 = pad_state(c, PadPart::R1);
    out.l2 = pad_state(c, PadPart::L2);
    out.r2 = pad_state(c, PadPart::R2);
    out.select = pad_state(c, PadPart::Select);
    out.start = pad_state(c, PadPart::Start);
    out.menu = pad_state(c, PadPart::Menu);
    out.left_stick = pad_state(c, PadPart::LeftStick);
    out.right_stick = pad_state(c, PadPart::RightStick);
    return out;
}

[[nodiscard]] ::CanvasView canvas_view(const CanvasModel& c) {
    ::CanvasView out{};
    out.kind = slint_canvas_kind(c.kind);
    out.lights = pad_lights(c);
    out.step_text = slint::SharedString{c.step.label().c_str()};
    out.prompt = slint::SharedString{c.prompt.c_str()};
    out.device = slint::SharedString{c.device.c_str()};
    out.plot_shown = c.plot.shown;
    out.plot_x = c.plot.x.as_thousandths();
    out.plot_y = c.plot.y.as_thousandths();
    out.plot_ring = c.plot.ring.as_thousandths();
    return out;
}

[[nodiscard]] std::vector<::CanvasBar> canvas_bars(const CanvasModel& c) {
    std::vector<::CanvasBar> out;
    for (const AxisBar& bar : c.bars) {
        if (bar.name.empty())
            break;
        ::CanvasBar row{};
        row.name = slint::SharedString{bar.name.c_str()};
        row.level = bar.level.as_thousandths();
        out.push_back(std::move(row));
    }
    return out;
}

[[nodiscard]] MenuRow menu_row(const PageDescription::Row& row, const HdTheme& theme) {
    MenuRow out{};
    out.label = slint::SharedString{row.label.c_str()};
    out.value = slint::SharedString{row.value.c_str()};
    out.kind = slint_kind(row.kind);
    out.icon = slint_icon(row.icon);
    out.value_icon = slint_icon(row.value_icon);
    out.mark_changed = row.marks.has(RowMarks::Mark::Changed);
    out.mark_this_core = row.marks.has(RowMarks::Mark::ThisCore);
    out.mark_overridden = row.marks.has(RowMarks::Mark::Overridden);
    out.mark_next_core = row.marks.has(RowMarks::Mark::NextCore);
    out.mark_reboot = row.marks.has(RowMarks::Mark::Reboot);
    out.mark_not_implemented = row.marks.has(RowMarks::Mark::NotImplemented);
    out.mark_not_saved = row.marks.has(RowMarks::Mark::NotSaved);
    out.mark_unsaved = row.marks.has(RowMarks::Mark::Unsaved);
    out.selected = row.selected;
    out.enabled = row.enabled;
    out.steps = row.steps;
    out.fill = row.fill.part_of(kSlintFillScale);
    out.tier = slint_tier(row.tier);
    if (row.tier == RowTier::Shelf) {
        const HdTint tint = hd_core_tint(theme, row.value.view());
        out.tint = color_of(tint.fill);
        out.tint_ink = color_of(tint.ink);
    }
    return out;
}

[[nodiscard]] slint::SharedString shared(std::string_view s) {
    return slint::SharedString{s};
}

[[nodiscard]] HdCaption cue_text(RowCount at, RowCount total) {
    const infra::DecimalText at_text = at.text();
    const infra::DecimalText total_text = total.text();
    HdCaption out{};
    (void)out.assign(at_text.view());
    (void)out.append(" / ");
    (void)out.append(total_text.view());
    return out;
}

[[nodiscard]] HeaderStatus header_status(const HdStatusSlots& slots) {
    std::vector<::IconId> icons;
    for (const IconId icon : slots.icons) {
        if (icon != IconId::None)
            icons.push_back(slint_icon(icon));
    }
    std::vector<HeaderMark> marks;
    for (const HdIndicatorMark& row : kHdIndicatorMarks) {
        if (!slots.indicators.contains(row.id))
            continue;
        HeaderMark mark{};
        mark.icon = slint_icon(row.icon);
        mark.word = shared(row.word);
        marks.push_back(std::move(mark));
    }
    HeaderStatus out{};
    out.icons = std::make_shared<slint::VectorModel<::IconId>>(std::move(icons));
    out.clock = shared(slots.clock.view());
    out.marks = std::make_shared<slint::VectorModel<HeaderMark>>(std::move(marks));
    return out;
}

struct NoteSpace {
    RowExtent banner_h{};
    RowExtent notes_h{};
    RowExtent key_h{};
};

[[nodiscard]] NoteSpace note_space(const HdMetrics& m, const PageDescription& page) noexcept {
    constexpr Ratio kLead{.num = Ratio::Term::of(5), .den = Ratio::Term::of(4)};
    constexpr RowCount kOneLine{1};
    constexpr RowCount kFrameSides{2};
    constexpr HdPx kLowTier{540};
    constexpr RowCount kHelpLines{2};

    const RowPitch caption_line = m.font_caption.scaled_down(kLead).pitch();
    const RowPitch small_line = m.font_small.scaled_down(kLead).pitch();
    NoteSpace out{};
    if (!page.banner.empty())
        out.banner_h = kOneLine.extent(caption_line)
            + kFrameSides.extent((m.card_pad + m.stroke).pitch())
            + kOneLine.extent(m.gap.pitch());
    if (!page.help.empty() || !page.key_line.empty()) {
        out.key_h = kOneLine.extent(small_line);
        const RowCount lines = m.tier <= kLowTier ? kOneLine : kHelpLines;
        out.notes_h = lines.extent(caption_line) + out.key_h;
    }
    return out;
}

[[nodiscard]] HdMetrics with_notes(HdMetrics m, const NoteSpace& space) noexcept {
    m.list_top = m.list_top.grown_by(space.banner_h);
    m.help_top = m.help_top.shrunk_by(space.notes_h);
    return m;
}

[[nodiscard]] MenuRow hub_row(const PageDescription::Hub& hub, std::size_t i) {
    const PageDescription::Hub::Item& item = hub.items[i];
    MenuRow out{};
    out.label = slint::SharedString{item.label.c_str()};
    out.kind = ::RowKind::Action;
    out.icon = slint_icon(item.icon);
    out.selected = RowIndex::truncating(i) == hub.open;
    out.enabled = item.enabled;
    out.tier = ::RowTier::Verb;
    return out;
}

[[nodiscard]] HdDirty dirty_rects(
    const slint_plat::SoftwareRenderer::PhysicalRegion& region,
    std::int32_t panel_w,
    std::int32_t panel_h,
    HdDirty out = {}
) {
    constexpr std::size_t kPass = 3;
    static_assert(2 * kPass <= HdDirty::kMaxRects);
    const HdRect panel{0, 0, panel_w, panel_h};
    const std::size_t end = std::min<std::size_t>(out.count + kPass, HdDirty::kMaxRects);
    for (auto piece : region.rectangles()) {
        const HdRect box =
            HdRect{
                static_cast<std::int32_t>(piece.origin.x),
                static_cast<std::int32_t>(piece.origin.y),
                static_cast<std::int32_t>(piece.size.width),
                static_cast<std::int32_t>(piece.size.height)
            }
                .intersect(panel);
        if (box.is_empty())
            continue;
        if (out.count < end) {
            out.rects[out.count++] = box;
            continue;
        }
        out.rects[end - 1] = out.rects[end - 1].union_with(box);
    }
    return out;
}

}

template <class C>
struct Scene {
    std::optional<slint::ComponentHandle<C>> ui{};
    std::shared_ptr<slint::VectorModel<MenuRow>> rows{};
    std::shared_ptr<slint::VectorModel<MenuRow>> pinned{};
    std::shared_ptr<slint::VectorModel<MenuRow>> choices{};
    std::shared_ptr<slint::VectorModel<MenuRow>> hub{};
    std::shared_ptr<slint::VectorModel<HelpItem>> help{};
    std::shared_ptr<slint::VectorModel<::CanvasBar>> canvas_bars{};
    std::optional<HdOsdStatus::Badge> badge{};
    HdStatusSlots status_slots{};
    bool drawn = false;
};

template <class C>
struct SlintRasterOf<C>::Impl {
    explicit Impl(const HdTemplateTraits& t) : traits(t) {}

    HdTemplateTraits traits;
    HdTheme theme{};
    HdLayout layout{};
    HdMetrics metrics{};
    HdMetrics card_metrics{};
    PageDescription fitted{};
    RowIndex fit_top{};
    decltype(PageDescription::title) fit_title{};
    RowCount fit_total{};
    NoteSpace space{};
    bool have_theme = false;
    bool force_full = false;
    infra::OptRef<Plat> plat{};
    std::unique_ptr<Scene<C>> scene{};

    void drop_scene() {

        if (scene && scene->ui)
            (*scene->ui)->hide();
        if (plat)
            plat->adapter.reset();
        scene.reset();
    }

    void push_theme() {
        if (!scene || !scene->ui || !have_theme)
            return;
        const HdMetrics& m = metrics;
        auto& tok = (*scene->ui)->template global<Theme>();
        tok.set_primary(color_of(theme.primary));
        tok.set_accent(color_of(theme.accent));
        tok.set_text(color_of(theme.text));
        tok.set_bg_bar(color_of(theme.bg_bar));
        tok.set_card(color_of(theme.card));
        const HdThemeGlass& glass = theme.glass;
        tok.set_ground(
            color_of(glass.on() ? glass.ground_key : hd_ground_fill(theme, traits.ground))
        );
        tok.set_plate(color_of(glass.on() ? glass.plate_key : theme.card));
        tok.set_band(color_of(glass.on() ? glass.ground_key : theme.bg_bar));
        tok.set_border_subtle(color_of(theme.border_subtle));
        tok.set_border_mid(color_of(theme.border_mid));
        tok.set_text_label(color_of(theme.text_label));
        tok.set_selection_fill(color_of(theme.selection_fill));
        tok.set_on_accent(color_of(theme.on_accent));
        tok.set_cue_spent(color_of(theme.cue_spent));
        tok.set_control_edge(color_of(theme.control_edge));
        tok.set_window(color_of(theme.window));
        tok.set_window_focus(color_of(theme.window_focus));
        tok.set_on_window_focus(color_of(theme.on_window_focus));
        tok.set_window_hand(color_of(theme.window_hand));
        tok.set_family(shared(traits.family));
        tok.set_subtitle_sep(shared(traits.subtitle_sep));
        tok.set_weight_normal(400);
        tok.set_weight_selected(500);
        tok.set_weight_bold(700);
        tok.set_font_title(m.font_title.as_length());
        tok.set_font_body(m.font_body.as_length());
        tok.set_font_caption(m.font_caption.as_length());
        tok.set_font_small(m.font_small.as_length());
        tok.set_inset_x(m.inset_x.as_length());
        tok.set_inset_y(m.inset_y.as_length());
        tok.set_pad_right(m.pad_right.as_length());
        tok.set_header_gap(m.header_gap.as_length());
        tok.set_list_top(m.list_top.grown_by(space.banner_h).as_length());
        tok.set_help_top(m.help_top.as_length());
        tok.set_banner_h(space.banner_h.as_length());
        tok.set_notes_h(space.notes_h.as_length());
        tok.set_key_h(space.key_h.as_length());
        tok.set_help_pad(m.help_pad.as_length());
        tok.set_gap(m.gap.as_length());
        tok.set_row_h(m.row_h.as_length());
        tok.set_sep_h(hd_sep_h(m.row_h).as_length());
        tok.set_row_pad(m.row_pad.as_length());
        tok.set_card_pad(m.card_pad.as_length());
        tok.set_radius_md(m.radius_md.as_length());
        tok.set_radius_sm(m.radius_sm.as_length());
        tok.set_stroke(m.stroke.as_length());
        tok.set_hair(1.f);
        tok.set_focus_stroke(m.focus_stroke.as_length());
        tok.set_ring_w(m.ring_w.as_length());
        tok.set_press_edge(m.press_edge.as_length());
        tok.set_glyph(m.glyph.as_length());
        tok.set_icon(m.icon.as_length());
        tok.set_icon_hub(m.icon_hub.as_length());
        tok.set_row_icon(m.icon.as_length());
        tok.set_high_contrast(theme.reading.contrast == HdContrast::High);
        tok.set_button_h(m.button_h.as_length());
        tok.set_track_h(m.track_h.as_length());
        tok.set_pixel(hd_art_pixel(m, traits.pixel_em).as_length());
    }

    void apply_size() {
        const HdRect box = hd_menu_box(layout);
        if (!scene || !scene->ui || box.is_empty())
            return;
        const auto pw = static_cast<std::uint32_t>(box.w);
        const auto ph = static_cast<std::uint32_t>(box.h);
        if (plat)
            plat->size = slint::PhysicalSize{{pw, ph}};
        if (plat && plat->adapter)
            plat->adapter->size_ = plat->size;
        auto& win = (*scene->ui)->window();
        win.dispatch_scale_factor_change_event(1.f);
        win.dispatch_resize_event(
            slint::LogicalSize{{static_cast<float>(box.w), static_cast<float>(box.h)}}
        );
    }

    void adopt_layout(const HdLayout& next) {
        layout = next;
        const HdRect card = hd_menu_box(next);
        const auto size = OutputSize{
            OutputPixels::of(std::max(0, next.surface.w)),
            OutputPixels::of(std::max(0, card.h))
        };
        card_metrics = hd_snap_type(
            hd_reading_type(hd_metrics(size), theme.reading.text),
            traits.pixel_em
        );
        metrics = hd_under_band(card_metrics, HdPx::of(next.band.h));
    }

    const PageDescription& fit(const PageDescription& described) {
        const bool railed = layout.band.is_empty()
            && !described.hub.count.empty()
            && !described.hub.depth.empty();
        const HdBodyRoom room{
            .card_w = HdPx::of(layout.panel.w),
            .railed = railed,
            .pixel_em = traits.pixel_em
        };
        const PageDescription page = hd_wrap_body(described, hd_body_columns(metrics, room));
        if (!(page.title == fit_title) || page.total != fit_total) {
            fit_title = page.title;
            fit_total = page.total;
            fit_top = page.first;
        }
        space = note_space(metrics, page);
        const HdMetrics list_m = with_notes(metrics, space);
        const HdMetrics card_m = with_notes(card_metrics, note_space(card_metrics, page));

        const HdPx card_pitch = plan_panel(card_m, page).row_h;
        const HdPx pitch = theme.reading.text == HdTextSize::Large
            ? std::max(card_pitch, list_m.row_h)
            : card_pitch;
        const HdFit f = hd_fit_rows(list_m, page, pitch, fit_top);
        fit_top = f.top;
        fitted = f.page;
        return fitted;
    }

    [[nodiscard]] bool ensure() {
        const HdRect box = hd_menu_box(layout);
        if (!have_theme || box.is_empty())
            return have_theme;
        if (shared_platform() == nullptr) {
            auto made = std::make_unique<Plat>();
            made->size = slint::PhysicalSize{
                {static_cast<std::uint32_t>(box.w), static_cast<std::uint32_t>(box.h)}
            };
            shared_platform() = made.get();
            slint_plat::set_platform(std::move(made));
        }
        plat = infra::opt_ref_of(shared_platform());
        if (!scene) {
            scene = std::make_unique<Scene<C>>();
            scene->ui = C::create();
            (*scene->ui)->show();
            push_theme();
        }
        apply_size();
        return plat && plat->adapter && scene->ui.has_value();
    }

    template <class Row, class Bind>
    static void put(
        std::shared_ptr<slint::VectorModel<Row>>& model,
        std::vector<Row> next,
        Bind bind
    ) {
        if (!model || model->row_count() != next.size()) {
            model = std::make_shared<slint::VectorModel<Row>>(std::move(next));
            bind(model);
            return;
        }
        for (std::size_t i = 0; i < next.size(); ++i) {
            const auto cur = model->row_data(i);
            if (!cur || !(*cur == next[i]))
                model->set_row_data(i, next[i]);
        }
    }

    void sync(const PageDescription& described) {
        const PageDescription& page = fit(described);
        auto& ui = *scene->ui;
        const HdPanelPlan plan = plan_panel(with_notes(metrics, space), page);
        const auto set_if = [](auto cur, auto next, auto apply) {
            if (cur != next)
                apply(next);
        };
        set_if(
            ui->get_heading_text(),
            slint::SharedString{page.title.c_str()},
            [&](const slint::SharedString& v) { ui->set_heading_text(v); }
        );
        set_if(
            ui->get_core_text(),
            shared(hd_crumb_core(page.crumb.view())),
            [&](const slint::SharedString& v) { ui->set_core_text(v); }
        );
        set_if(
            ui->get_subtitle_text(),
            shared(page.subtitle.view()),
            [&](const slint::SharedString& v) { ui->set_subtitle_text(v); }
        );
        auto& tok = ui->template global<Theme>();
        const IconEdge row_icon = page.hub_icons ? metrics.icon_hub : metrics.icon;
        set_if(tok.get_row_icon(), row_icon.as_length(), [&](float v) { tok.set_row_icon(v); });
        set_if(tok.get_row_h(), plan.row_h.as_length(), [&](float v) { tok.set_row_h(v); });
        set_if(tok.get_sep_h(), plan.sep_h.as_length(), [&](float v) { tok.set_sep_h(v); });
        set_if(
            tok.get_list_top(),
            metrics.list_top.grown_by(space.banner_h).as_length(),
            [&](float v) { tok.set_list_top(v); }
        );
        set_if(tok.get_banner_h(), space.banner_h.as_length(), [&](float v) {
            tok.set_banner_h(v);
        });
        set_if(tok.get_notes_h(), space.notes_h.as_length(), [&](float v) { tok.set_notes_h(v); });
        set_if(tok.get_key_h(), space.key_h.as_length(), [&](float v) { tok.set_key_h(v); });
        auto& notes = ui->template global<PageNotes>();
        set_if(notes.get_help(), shared(page.help.view()), [&](const slint::SharedString& v) {
            notes.set_help(v);
        });
        set_if(
            notes.get_key_line(),
            shared(page.key_line.view()),
            [&](const slint::SharedString& v) { notes.set_key_line(v); }
        );
        set_if(notes.get_banner(), shared(page.banner.view()), [&](const slint::SharedString& v) {
            notes.set_banner(v);
        });
        const bool choice = page.shape == PageDescription::Shape::Choice;
        set_if(ui->get_choice_shape(), choice, [&](bool v) { ui->set_choice_shape(v); });
        set_if(ui->get_choice_stacked(), plan.choice_stacked, [&](bool v) {
            ui->set_choice_stacked(v);
        });
        set_if(ui->get_main_h(), plan.main_h.as_length(), [&](float v) { ui->set_main_h(v); });
        set_if(ui->get_pinned_y(), plan.pinned_y.as_length(), [&](float v) {
            ui->set_pinned_y(v);
        });
        set_if(ui->get_pinned_h(), plan.pinned_h.as_length(), [&](float v) {
            ui->set_pinned_h(v);
        });
        set_if(ui->get_choice_y(), plan.choice_y.as_length(), [&](float v) {
            ui->set_choice_y(v);
        });
        set_if(ui->get_choice_h(), plan.choice_h.as_length(), [&](float v) {
            ui->set_choice_h(v);
        });
        set_if(ui->get_across(), hd_runs_across(traits, page), [&](bool v) { ui->set_across(v); });
        set_if(ui->get_band_h(), static_cast<float>(layout.band.h), [&](float v) {
            ui->set_band_h(v);
        });
        set_if(ui->get_card_w(), static_cast<float>(layout.panel.w), [&](float v) {
            ui->set_card_w(v);
        });
        set_if(
            ui->get_band_focus(),
            !page.hub.count.empty() && page.hub.depth.empty(),
            [&](bool v) { ui->set_band_focus(v); }
        );
        set_if(ui->get_list_first(), page.first.as_int(), [&](int v) { ui->set_list_first(v); });
        set_if(ui->get_list_total(), page.total.as_int(), [&](int v) { ui->set_list_total(v); });
        set_if(ui->get_rail_at(), page.letter.rail_slot(), [&](int v) { ui->set_rail_at(v); });
        const auto rail_text = page.letter.rail_text();
        set_if(
            ui->get_rail_text(),
            slint::SharedString{rail_text.data()},
            [&](const slint::SharedString& v) { ui->set_rail_text(v); }
        );
        set_if(ui->get_cue_shown(), plan.cue, [&](bool v) { ui->set_cue_shown(v); });
        set_if(ui->get_cue_up(), plan.cue_up, [&](bool v) { ui->set_cue_up(v); });
        set_if(ui->get_cue_down(), plan.cue_down, [&](bool v) { ui->set_cue_down(v); });
        set_if(
            ui->get_cue_text(),
            shared(cue_text(plan.cue_at, plan.cue_total).view()),
            [&](const slint::SharedString& v) { ui->set_cue_text(v); }
        );
        set_if(
            ui->get_caption_text(),
            shared(hd_now_playing(hd_crumb_core(page.crumb.view())).view()),
            [&](const slint::SharedString& v) { ui->set_caption_text(v); }
        );
        const HdScrollCounts counts = hd_scroll_counts(page.first, page.listed(), plan.cue_total);
        set_if(
            ui->get_above_text(),
            shared(counts.above.view()),
            [&](const slint::SharedString& v) { ui->set_above_text(v); }
        );
        set_if(
            ui->get_below_text(),
            shared(counts.below.view()),
            [&](const slint::SharedString& v) { ui->set_below_text(v); }
        );
        set_if(
            ui->get_above_count(),
            shared(counts.above_n.view()),
            [&](const slint::SharedString& v) { ui->set_above_count(v); }
        );
        set_if(
            ui->get_below_count(),
            shared(counts.below_n.view()),
            [&](const slint::SharedString& v) { ui->set_below_count(v); }
        );
        const auto rows = page.listed().first_in(page.rows);
        const bool shelf = std::ranges::any_of(rows, [](const PageDescription::Row& r) {
            return r.tier == RowTier::Shelf;
        });
        set_if(
            ui->get_shelf_caption_text(),
            shared(shelf ? kHdShelfCaption : std::string_view{}),
            [&](const slint::SharedString& v) { ui->set_shelf_caption_text(v); }
        );
        set_if(
            ui->get_strip_caption_text(),
            shared(kHdStripCaption),
            [&](const slint::SharedString& v) { ui->set_strip_caption_text(v); }
        );

        std::vector<MenuRow> main;
        std::vector<MenuRow> pinned;
        std::vector<MenuRow> choices;
        for (RowIndex i{}; i < RowIndex{} + plan.main_count; i += kOneRow)
            main.push_back(menu_row(page.row(i), theme));
        for (RowIndex i = plan.pinned_first; i < plan.pinned_first + plan.pinned_count;
             i += kOneRow)
            pinned.push_back(menu_row(page.row(i), theme));
        for (RowIndex i = plan.choice_first; i < plan.choice_first + plan.choice_count;
             i += kOneRow)
            choices.push_back(menu_row(page.row(i), theme));
        put<MenuRow>(scene->rows, std::move(main), [&](auto m) { ui->set_entries(m); });
        put<MenuRow>(scene->pinned, std::move(pinned), [&](auto m) { ui->set_pinned_entries(m); });
        put<MenuRow>(scene->choices, std::move(choices), [&](auto m) { ui->set_choices(m); });

        const bool walks = !layout.band.is_empty() && page.hub.depth.empty();
        const HdHelp help = hd_help(
            page.footer.view(),
            plan.steps  ? HdHelp::Lr::Change
                : walks ? HdHelp::Lr::Move
                        : HdHelp::Lr::None,
            page.confirm
        );
        std::vector<HelpItem> items;
        for (std::uint8_t i = 0; i < help.count; ++i) {
            HelpItem it{};
            it.glyph = slint_glyph(help.items[i].glyph);
            it.label = shared(help.items[i].label);
            items.push_back(it);
        }
        put<HelpItem>(scene->help, std::move(items), [&](auto m) { ui->set_help(m); });
    }

    void sync_band(const PageDescription& page) {
        auto& ui = *scene->ui;
        if (ui->get_hub_at() != page.hub.open.as_int())
            ui->set_hub_at(page.hub.open.as_int());
        const bool lit = !page.hub.count.empty() && page.hub.depth.empty();
        if (ui->get_band_lit() != lit)
            ui->set_band_lit(lit);
        std::vector<MenuRow> hub;
        const auto shown = page.hub.count.first_in(page.hub.items);
        for (std::size_t i = 0; i < shown.size(); ++i)
            hub.push_back(hub_row(page.hub, i));
        put<MenuRow>(scene->hub, std::move(hub), [&](auto m) { ui->set_hub_entries(m); });
    }

    void sync_loading(const PageDescription& page, HdMotion motion) {
        auto& ui = *scene->ui;
        const bool loading = hd_runs_full(page);
        if (ui->get_loading() != loading)
            ui->set_loading(loading);
        if (!loading)
            return;
        const auto set_text = [](slint::SharedString cur, std::string_view next, auto apply) {
            if (std::string_view{cur} != next)
                apply(shared(next));
        };
        set_text(ui->get_loading_title(), page.title.view(), [&](const slint::SharedString& v) {
            ui->set_loading_title(v);
        });
        set_text(ui->get_loading_system(), page.crumb.view(), [&](const slint::SharedString& v) {
            ui->set_loading_system(v);
        });
        set_text(
            ui->get_loading_caption(),
            hd_gauge_caption(page.gauge).view(),
            [&](const slint::SharedString& v) { ui->set_loading_caption(v); }
        );
        const auto gauge = slint_gauge(page.gauge.kind);
        if (ui->get_loading_gauge() != gauge)
            ui->set_loading_gauge(gauge);
        if (ui->get_loading_fill() != page.gauge.fill.part_of(kSlintFillScale))
            ui->set_loading_fill(page.gauge.fill.part_of(kSlintFillScale));
        const auto look = slint_look(traits.loading);
        if (ui->get_loading_look() != look)
            ui->set_loading_look(look);
        if (ui->get_loading_motion() != motion.since.count())
            ui->set_loading_motion(motion.since.count());
    }

    void sync_canvas(const PageDescription& page) {
        auto& ui = *scene->ui;
        const bool shown = page.shape == PageDescription::Shape::Canvas;
        if (ui->get_canvas_shown() != shown)
            ui->set_canvas_shown(shown);
        if (!shown)
            return;
        const ::CanvasView view = canvas_view(page.canvas);
        if (!(ui->get_canvas_view() == view))
            ui->set_canvas_view(view);
        put<::CanvasBar>(scene->canvas_bars, canvas_bars(page.canvas), [&](auto m) {
            ui->set_canvas_bars(m);
        });
    }

    void sync_badge(const HdBadgeView& badge) {
        if (!scene || !scene->ui)
            return;
        if (scene->badge != badge.badge) {
            (*scene->ui)->set_badge_text(shared(hd_badge_text(badge.badge)));
            (*scene->ui)->set_badge_state(static_cast<int>(badge.badge));
            scene->badge = badge.badge;
        }
        if (scene->status_slots != badge.slots) {
            (*scene->ui)->set_header_status(header_status(badge.slots));
            scene->status_slots = badge.slots;
        }
    }
};

template <class C>
SlintRasterOf<C>::SlintRasterOf(const HdTemplateTraits& traits)
    : impl_(std::make_unique<Impl>(traits)) {}

template <class C>
SlintRasterOf<C>::~SlintRasterOf() {
    if (!impl_ || !impl_->scene)
        return;

    if (current_seat() != SeatTag::HdOsd) {
        fatal(
            Error{Errc::negotiation, ERR_SITE(), 0},
            "SlintRasterOf: a Slint scene outlived the panel seat"
        );
    }
    impl_->drop_scene();
}

template <class C>
bool SlintRasterOf<C>::open_(const HdTheme& theme, const HdLayout& layout) {
    impl_->theme = theme;
    impl_->adopt_layout(layout);
    impl_->have_theme = true;
    impl_->push_theme();
    return impl_->ensure();
}

template <class C>
HdDirty SlintRasterOf<C>::render_(
    const PageDescription& page,
    const HdBadgeView& badge,
    PxPlane panel
) {
    if (!impl_->ensure())
        return {};
    const HdRect box = hd_menu_box(impl_->layout);
    const auto ph = box.h;
    const auto pw = box.w;
    if (box.is_empty() || !panel.bounds().contains(HdRect{0, 0, pw, ph}))
        return {};
    auto* pixels = reinterpret_cast<slint_plat::Rgb565Pixel*>(panel.pixels.data());
    const auto draw = [&](HdDirty so_far) {
        slint_plat::update_timers_and_animations();
        const auto region = impl_->plat->adapter->renderer_.render(
            std::span<slint_plat::Rgb565Pixel>{pixels, panel.pixels.size()},
            panel.row_px
        );
        return dirty_rects(region, pw, ph, so_far);
    };

    impl_->sync_band(page);
    const bool band_pass = !impl_->layout.band.is_empty() && impl_->scene->drawn;
    HdDirty out = band_pass ? draw({}) : HdDirty{};
    impl_->sync(page);
    impl_->sync_loading(page, badge.motion);
    impl_->sync_canvas(page);
    impl_->sync_badge(badge);
    out = draw(out);
    impl_->scene->drawn = true;
    const bool full = impl_->force_full;
    impl_->force_full = false;
    if (full)
        return HdDirty{.rects = {HdRect{0, 0, pw, ph}}, .count = 1};
    return out;
}

template <class C>
void SlintRasterOf<C>::close_() {
    if (!impl_)
        return;
    impl_->drop_scene();
}

template <class C>
void SlintRasterOf<C>::relayout_(const HdLayout& layout) {
    impl_->adopt_layout(layout);
    impl_->drop_scene();
    impl_->force_full = true;
}

template class SlintRasterOf<HdTemplateZaparoo>;
template class SlintRasterOf<HdTemplateQuickBar>;
template class SlintRasterOf<HdTemplateGuide>;
template class SlintRasterOf<HdTemplatePixel>;

std::unique_ptr<HdRaster> make_hd_raster(HdTemplateId id) {
    switch (id) {
        case HdTemplateId::Zaparoo:
            return std::make_unique<SlintRasterOf<HdTemplateZaparoo>>(hd_template_traits(id));
        case HdTemplateId::QuickBar:
            return std::make_unique<SlintRasterOf<HdTemplateQuickBar>>(hd_template_traits(id));
        case HdTemplateId::Guide:
            return std::make_unique<SlintRasterOf<HdTemplateGuide>>(hd_template_traits(id));
        case HdTemplateId::Pixel:
            return std::make_unique<SlintRasterOf<HdTemplatePixel>>(hd_template_traits(id));
    }
    return nullptr;
}

HdRasters make_hd_rasters() {
    HdRasters out{};
    for (std::size_t i = 0; i < out.size(); ++i)
        out[i] = make_hd_raster(static_cast<HdTemplateId>(i));
    return out;
}

}
