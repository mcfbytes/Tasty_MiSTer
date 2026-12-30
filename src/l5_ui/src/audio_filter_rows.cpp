// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/audio_filter_rows.h"

#include <cstddef>
#include <utility>

#include "app/audio_pump.h"
#include "infra/fixed_str.h"
#include "infra/path_parts.h"
#include "svc/card_dirs.h"
#include "svc/filter_files.h"
#include "svc/types.h"
#include "ui/browser_launch.h"
#include "ui/browser_session.h"
#include "ui/osd_renderer.h"
#include "ui/page_context.h"
#include "ui/page_id.h"

namespace mister::ui {

namespace {

using FileNameField = FixedStr<26, StrFit::Clip>;
constexpr std::string_view kNoFile = "< none >";

}

std::string_view filter_file_base(std::string_view name) noexcept {
    return infra::basename(name);
}

std::string filter_file_row(std::string_view name) {
    const std::string_view base = filter_file_base(name);
    FileNameField field{};
    (void)field.assign(base.empty() ? kNoFile : base);
    std::string s{" "};
    s.append(field.view());
    s.append(FileNameField::kCapacity - field.view().size(), ' ');
    s.push_back(' ');
    s.push_back(glyph_char(Glyph::SubmenuArrow));
    s.push_back(' ');
    return s;
}

std::string_view filter_file_value(std::string_view name) noexcept {
    const std::string_view base = filter_file_base(name);
    return base.empty() ? kNoFile : base;
}

bool AudioFilterRows::shown(const PageView& at) const noexcept {
    TASTY_SEAT_BODY(AudioFilterRows);
    return at.ctx.audio && at.ctx.audio->pump.filter_answered();
}

bool AudioFilterRows::enabled_(const PageView& at) const noexcept {
    return at.ctx.audio && at.ctx.audio->pump.filter_enable() == svc::AfilterEnable::On;
}

std::string AudioFilterRows::classic_text(Row r, const PageView& at) const {
    TASTY_SEAT_BODY(AudioFilterRows);
    switch (r) {
        case Row::Enable:
            return std::string{" Audio filter - "}.append(enabled_(at) ? "Custom" : "Internal");
        case Row::File:
            return filter_file_row(
                at.ctx.audio ? at.ctx.audio->pump.filter_name() : std::string_view{}
            );
    }
    return {};
}

bool AudioFilterRows::stippled(Row r, const PageView& at) const {
    TASTY_SEAT_BODY(AudioFilterRows);
    switch (r) {
        case Row::Enable:
            return !at.ctx.audio;
        case Row::File:
            return !enabled_(at) || !at.ctx.audio->pump.filter_dir_present();
    }
    return true;
}

std::string_view AudioFilterRows::hd_label(Row r) const noexcept {
    TASTY_SEAT_BODY(AudioFilterRows);
    switch (r) {
        case Row::Enable:
            return "Audio filter";
        case Row::File:
            return "Audio filter file";
    }
    return {};
}

std::string_view AudioFilterRows::hd_value(Row r, const PageView& at) const noexcept {
    TASTY_SEAT_BODY(AudioFilterRows);
    switch (r) {
        case Row::Enable:
            return enabled_(at) ? "Custom" : "Internal";
        case Row::File:
            return filter_file_value(
                at.ctx.audio ? at.ctx.audio->pump.filter_name() : std::string_view{}
            );
    }
    return {};
}

Transition AudioFilterRows::select(Row r, PageCall& at) {
    TASTY_SEAT_BODY(AudioFilterRows);
    if (!at.ctx.audio)
        return Transition{};
    switch (r) {
        case Row::Enable:
            at.ctx.audio->pump.set_filter_enabled(!enabled_(at.view()), at.ctx.audio->wire);
            return Transition{};
        case Row::File: {
            if (!enabled_(at.view()))
                return Transition{};
            if (!at.ctx.launches.browser) {
                refusals_.add();
                return Transition{};
            }
            BrowserSession::Request req;
            req.start_path = at.ctx.audio->pump.filter_picker_start();
            req.scan.include_dirs = true;
            req.policy.text_defaults = true;
            browsing_ = at.ctx.launches.browser->mint();
            req.ask = browsing_;
            return at.ctx.launches.browser->open(PageId::Browser, std::move(req));
        }
    }
    return Transition{};
}

void AudioFilterRows::step(Row r, CycleDir dir, OsdTree tree, PageCall& at) {
    TASTY_SEAT_BODY(AudioFilterRows);
    if (!at.ctx.audio)
        return;
    switch (r) {
        case Row::Enable:
            if (tree == OsdTree::Hd)
                at.ctx.audio->pump.set_filter_enabled(!enabled_(at.view()), at.ctx.audio->wire);
            return;
        case Row::File:
            if (enabled_(at.view()))
                at.ctx.audio->pump.step_filter(
                    dir == CycleDir::Next ? svc::FileStep::Next : svc::FileStep::Prev,
                    at.ctx.audio->wire
                );
            return;
    }
}

Transition AudioFilterRows::on_picked(const BrowserEntry&, std::string_view path, PageCall& at) {
    TASTY_SEAT_BODY(AudioFilterRows);
    if (!at.ctx.audio) {
        refusals_.add();
        return Transition::pop();
    }
    at.ctx.audio->pump.set_filter(
        svc::FilterFiles{svc::kAudioFilterDir}.strip(path),
        at.ctx.audio->wire
    );
    return Transition::pop();
}

Transition AudioFilterRows::on_cancel(PageCall&) {
    TASTY_SEAT_BODY(AudioFilterRows);
    return Transition::pop();
}

std::optional<Transition> AudioFilterRows::answer(const PopupAnswer& answer, PageCall& at) {
    TASTY_SEAT_BODY(AudioFilterRows);
    const auto browsed = answer.answering<BrowseAnswer>(browsing_);
    if (!browsed)
        return std::nullopt;
    return deliver(*browsed, *this, at);
}

}
