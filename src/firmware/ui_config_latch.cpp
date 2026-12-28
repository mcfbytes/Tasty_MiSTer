// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui_config_latch.h"

#include "app/hd/hd_look_ini.h"
#include "app/hd/hd_osd_screen.h"
#include "app/recents/recents_store.h"
#include "hd_osd_block.h"
#include "report.h"
#include "svc/read_bounded.h"
#include "ui/glyph_font.h"
#include "ui/menu_model.h"
#include "ui/osd_renderer.h"
#include "ui/page_context.h"
#include "ui_sink.h"

namespace mister::fw {

UiConfigLatch::Followed UiConfigLatch::followed_(const svc::ConfigSnapshot& cfg) const {
    app::hd::HdRenderKnobs knobs = hd_render_knobs_of(cfg);

    knobs.logo.rotation = seen_.knobs.logo.rotation;
    knobs.logo.direct_video = seen_.knobs.logo.direct_video;
    return Followed{
        .bt_reset_before_pair = cfg.bt_reset_before_pair(),
        .osd_rotate = cfg.osd_rotate(),
        .log_file_entry = cfg.log_file_entry(),
        .screenshot_info = cfg.screenshot_info(),
        .recents = cfg.recents(),
        .hd_style = cfg.hd_style(),
        .look = app::hd::hd_look_from_ini(cfg),
        .knobs = knobs,
        .menu = ui::menu_knobs_of(cfg),
        .font = std::string{cfg.font()},
        .fb_shrink = app::FbShrink::of_ini(cfg.fb_size_ini()),
        .crt_console = app::CrtConsole::of(cfg)
    };
}

void UiConfigLatch::seed(const svc::ConfigSnapshot& boot) {
    seen_.knobs = hd_render_knobs_of(boot);
    seen_ = followed_(boot);
}

void UiConfigLatch::follow(const svc::ConfigSnapshot& cfg) {
    TASTY_SEAT_BODY(UiConfigLatch);
    if (!to_)
        return;
    const Followed now = followed_(cfg);
    const Targets& to = *to_;
    if (now.bt_reset_before_pair != seen_.bt_reset_before_pair)
        to.ctx.bt_reset_before_pair = now.bt_reset_before_pair;
    if (now.osd_rotate != seen_.osd_rotate)
        to.ctx.osd_rotate = now.osd_rotate;
    if (now.log_file_entry != seen_.log_file_entry)
        to.sink.set_log_file_entry(now.log_file_entry);
    if (now.screenshot_info != seen_.screenshot_info)
        to.sink.set_screenshot_info(now.screenshot_info);
    if (now.recents != seen_.recents)
        to.recents.set_enabled(now.recents);
    if (now.hd_style != seen_.hd_style)
        to.model.set_osd_style(now.hd_style);
    if (now.look != seen_.look)
        to.model.set_hd_look(now.look);
    if (now.knobs != seen_.knobs && to.hd)
        to.hd->set_render_knobs(now.knobs);
    if (now.menu != seen_.menu) {
        to.ctx.menu = now.menu;
        to.model.set_menu_knobs(now.menu);
    }
    if (now.font != seen_.font)
        latch_font(now.font);
    if (now.fb_shrink != seen_.fb_shrink && to.fb)
        to.fb->set_shrink(now.fb_shrink);
    if (now.crt_console != seen_.crt_console && to.fb)
        to.fb->set_crt_console(now.crt_console);
    seen_ = now;
}

void UiConfigLatch::latch_font(std::string_view name) {
    if (!to_ || !to_->renderer)
        return;
    ui::OsdRenderer& renderer = *to_->renderer;
    if (name.empty()) {
        renderer.set_font(ui::GlyphFont::rom());
        return;
    }
    const auto bytes = svc::read_bounded(to_->ctx.files, name, ui::kFontFileMaxBytes);
    if (!bytes) {
        report("FONT file (the glyphs drawn stay)", bytes.error());
        return;
    }
    const Ex<ui::GlyphFont> font = ui::GlyphFont::load(*bytes);
    if (!font) {
        report("FONT file (the glyphs drawn stay)", font.error());
        return;
    }
    renderer.set_font(*font);
}

}
