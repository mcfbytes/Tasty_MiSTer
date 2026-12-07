// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/audio_filter_rows.h"

#include <cstddef>
#include <utility>

#include "app/audio_pump.h"
#include "infra/fixed_str.h"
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
    const std::size_t slash = name.rfind('/');
    return slash == std::string_view::npos ? name : name.substr(slash + 1);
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

void AudioFilterRows::bind(PageContext& ctx) noexcept {
    TASTY_SEAT_BODY(AudioFilterRows);
    audio_ = ctx.audio;
    browser_ = ctx.launches.browser;
}

bool AudioFilterRows::shown() const noexcept {
    TASTY_SEAT_BODY(AudioFilterRows);
    return audio_ && audio_->filter_answered();
}

bool AudioFilterRows::enabled_() const noexcept {
    return audio_ && audio_->filter_enable() == svc::AfilterEnable::On;
}

std::string AudioFilterRows::classic_text(Row r) const {
    TASTY_SEAT_BODY(AudioFilterRows);
    switch (r) {
        case Row::Enable:
            return std::string{" Audio filter - "}.append(enabled_() ? "Custom" : "Internal");
        case Row::File:
            return filter_file_row(audio_ ? audio_->filter_name() : std::string_view{});
    }
    return {};
}

bool AudioFilterRows::stippled(Row r) const {
    TASTY_SEAT_BODY(AudioFilterRows);
    switch (r) {
        case Row::Enable:
            return !audio_;
        case Row::File:
            return !enabled_() || !audio_->filter_dir_present();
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

std::string_view AudioFilterRows::hd_value(Row r) const noexcept {
    TASTY_SEAT_BODY(AudioFilterRows);
    switch (r) {
        case Row::Enable:
            return enabled_() ? "Custom" : "Internal";
        case Row::File:
            return filter_file_value(audio_ ? audio_->filter_name() : std::string_view{});
    }
    return {};
}

Transition AudioFilterRows::select(Row r) {
    TASTY_SEAT_BODY(AudioFilterRows);
    if (!audio_)
        return Transition{};
    switch (r) {
        case Row::Enable:
            audio_->set_filter_enabled(!enabled_());
            return Transition{};
        case Row::File: {
            if (!enabled_())
                return Transition{};
            if (!browser_) {
                refusals_.add();
                return Transition{};
            }
            BrowserSession::Request req;
            req.start_path = audio_->filter_picker_start();
            req.scan.include_dirs = true;
            req.policy.text_defaults = true;
            req.host = infra::opt_ref_of(static_cast<IBrowserHost*>(this));
            return browser_->open(PageId::Browser, std::move(req));
        }
    }
    return Transition{};
}

void AudioFilterRows::step(Row r, CycleDir dir, OsdTree tree) {
    TASTY_SEAT_BODY(AudioFilterRows);
    if (!audio_)
        return;
    switch (r) {
        case Row::Enable:
            if (tree == OsdTree::Hd)
                audio_->set_filter_enabled(!enabled_());
            return;
        case Row::File:
            if (enabled_())
                audio_->step_filter(
                    dir == CycleDir::Next ? svc::FileStep::Next : svc::FileStep::Prev
                );
            return;
    }
}

Transition AudioFilterRows::on_picked(const BrowserEntry&, std::string_view path) {
    TASTY_SEAT_BODY(AudioFilterRows);
    if (!audio_) {
        refusals_.add();
        return Transition::pop();
    }
    audio_->set_filter(svc::FilterFiles{svc::kAudioFilterDir}.strip(path));
    return Transition::pop();
}

Transition AudioFilterRows::on_cancel() {
    TASTY_SEAT_BODY(AudioFilterRows);
    return Transition::pop();
}

}
