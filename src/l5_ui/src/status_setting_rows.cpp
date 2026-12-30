// SPDX-License-Identifier: GPL-3.0-or-later
#include "ui/settings/status_setting_rows.h"

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

#include "app/audio_pump.h"
#include "app/hd/icon_id.h"
#include "infra/percent.h"
#include "infra/seat.h"
#include "infra/decimal_text.h"
#include "proto/types.h"
#include "ui/osd_renderer.h"
#include "ui/page_context.h"
#include "ui/audio_filter_rows.h"
#include "ui/settings/front_end_bg_row.h"
#include "ui/settings/core_audio_filter_row.h"
#include "ui/settings/core_volume_row.h"
#include "ui/settings/mute_row.h"
#include "ui/settings/volume_row.h"
#include "ui/transition.h"
#include "ui/volume_bar.h"

namespace mister::ui {
namespace {

using Row = app::hd::PageDescription::Row;
using RowKind = app::hd::PageDescription::RowKind;
using CoreVolume = app::AudioPump::CoreVolume;
using FilterEnable = app::AudioPump::FilterEnable;

constexpr std::string_view kVolumeLabel = "Volume";
constexpr std::string_view kMuteLabel = "Mute";
constexpr std::string_view kCoreVolumeLabel = "Core volume";
constexpr std::string_view kFilterLabel = "Audio filter";
constexpr std::string_view kOf = " of ";
constexpr std::string_view kInternal = "Internal";
constexpr std::string_view kCustom = "Custom";

struct RungNumber {
    std::uint8_t v = 0;

    [[nodiscard]] static constexpr RungNumber of(proto::Attenuation attenuation) noexcept {
        RungNumber rung{1};
        for (proto::Attenuation at = proto::Attenuation::quietest();
             at != attenuation && at.louder() != at;
             at = at.louder())
            rung = rung.next();
        return rung;
    }

    [[nodiscard]] constexpr RungNumber next() const noexcept {
        return RungNumber{static_cast<std::uint8_t>(v + 1u)};
    }

    [[nodiscard]] constexpr infra::Percent share_of(RungNumber count) const noexcept {
        return infra::Percent::share(v, infra::Percent::Whole{count.v});
    }

    [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

    friend constexpr bool operator==(RungNumber, RungNumber) = default;
};

constexpr RungNumber kVolumePositions = RungNumber::of(proto::Attenuation{});

struct Rung {
    RungNumber place{};
    RungNumber count{};
};

Rung volume_rung(proto::Attenuation attenuation) noexcept {
    return Rung{.place = RungNumber::of(attenuation), .count = kVolumePositions};
}

Rung core_rung(CoreVolume at, bool boost) noexcept {
    CoreVolume quietest = at;
    for (;;) {
        const CoreVolume next = quietest.stepped(proto::VolumeStep::Quieter, boost);
        if (next == quietest)
            break;
        quietest = next;
    }
    Rung rung{};
    for (CoreVolume at_rung = quietest;;) {
        rung.count = rung.count.next();
        if (at_rung == at)
            rung.place = rung.count;
        const CoreVolume next = at_rung.stepped(proto::VolumeStep::Louder, boost);
        if (next == at_rung)
            break;
        at_rung = next;
    }
    return rung;
}

void draw_rung(Row& row, Rung rung) {
    row.kind = RowKind::Bar;
    row.steps = true;
    row.fill = rung.place.share_of(rung.count);
    (void)row.value.assign(rung.place.text().view());
    (void)row.value.append(kOf);
    (void)row.value.append(rung.count.text().view());
}

proto::VolumeStep volume_step_of(CycleDir dir) noexcept {
    return dir == CycleDir::Next ? proto::VolumeStep::Louder : proto::VolumeStep::Quieter;
}

}

Row VolumeRow::describe(const RowView& cx) const {
    TASTY_SEAT_BODY(VolumeRow);
    Row row{};
    (void)row.label.assign(kVolumeLabel);
    row.icon = cx.at.ctx.audio->pump.model().muted() ? app::hd::IconId::SoundMuted
                                                     : app::hd::IconId::Sound;
    draw_rung(row, volume_rung(cx.at.ctx.audio->pump.model().attenuation()));
    return row;
}

std::string VolumeRow::classic_text(const PageView& at) const {
    TASTY_SEAT_BODY(VolumeRow);
    std::string text{"   Global Volume: "};
    if (at.ctx.audio->pump.model().muted())
        return text.append("< Mute >");
    return text.append(master_volume_bar(at.ctx.audio->pump));
}

Transition VolumeRow::select(const RowCx& cx) {
    TASTY_SEAT_BODY(VolumeRow);
    cx.at.ctx.audio->pump.toggle_mute(cx.at.ctx.audio->wire);
    return Transition{};
}

Transition VolumeRow::step(CycleDir dir, const RowCx& cx) {
    TASTY_SEAT_BODY(VolumeRow);
    cx.at.ctx.audio->pump.nudge(volume_step_of(dir), cx.at.ctx.audio->wire);
    return Transition{};
}

Row MuteRow::describe(const RowView& cx) const {
    TASTY_SEAT_BODY(MuteRow);
    const bool muted = cx.at.ctx.audio->pump.model().muted();
    Row row{};
    row.kind = RowKind::Toggle;
    row.steps = true;
    row.fill = muted ? infra::Percent::kFull : infra::Percent{};
    row.icon = muted ? app::hd::IconId::SoundMuted : app::hd::IconId::Sound;
    (void)row.label.assign(kMuteLabel);
    return row;
}

Transition MuteRow::select(const RowCx& cx) {
    TASTY_SEAT_BODY(MuteRow);
    cx.at.ctx.audio->pump.toggle_mute(cx.at.ctx.audio->wire);
    return Transition{};
}

Transition MuteRow::step(CycleDir, const RowCx& cx) {
    TASTY_SEAT_BODY(MuteRow);
    cx.at.ctx.audio->pump.toggle_mute(cx.at.ctx.audio->wire);
    return Transition{};
}

Row CoreVolumeRow::describe(const RowView& cx) const {
    TASTY_SEAT_BODY(CoreVolumeRow);
    const auto& model = cx.at.ctx.audio->pump.model();
    Row row{};
    (void)row.label.assign(kCoreVolumeLabel);
    draw_rung(row, core_rung(model.lead_with_boost(), model.has_boost()));
    return row;
}

std::string CoreVolumeRow::classic_text(const PageView& at) const {
    TASTY_SEAT_BODY(CoreVolumeRow);
    const CoreVolume own = at.ctx.audio->pump.model().lead_with_boost();

    std::string text{"    "};
    text.push_back(at.ctx.audio->pump.filter_answered() ? glyph_char(Glyph::CheatOff) : ' ');
    text.append("Core Volume: ").append(volume_bar({.own = own.attenuation()}));
    if (own.boosted())
        text.push_back('+');
    if (own.boosted_most())
        text.push_back('+');
    return text;
}

Transition CoreVolumeRow::select(const RowCx&) {
    TASTY_SEAT_BODY(CoreVolumeRow);
    return Transition{};
}

Transition CoreVolumeRow::step(CycleDir dir, const RowCx& cx) {
    TASTY_SEAT_BODY(CoreVolumeRow);
    cx.at.ctx.audio->pump.step_core_volume(volume_step_of(dir), cx.at.ctx.audio->wire);
    return Transition{};
}

bool CoreAudioFilterRow::shown(const RowView& cx) const {
    TASTY_SEAT_BODY(CoreAudioFilterRow);
    return cx.at.ctx.audio->pump.filter_answered();
}

Row CoreAudioFilterRow::describe(const RowView& cx) const {
    TASTY_SEAT_BODY(CoreAudioFilterRow);
    const bool custom = cx.at.ctx.audio->pump.filter_enable() == FilterEnable::On;
    const std::string_view file = filter_file_base(cx.at.ctx.audio->pump.filter_name());
    Row row{};
    row.kind = RowKind::Value;
    row.steps = true;
    (void)row.label.assign(kFilterLabel);
    (void)row.value.assign(!custom ? kInternal : file.empty() ? kCustom : file);
    return row;
}

Transition CoreAudioFilterRow::select(const RowCx& cx) {
    TASTY_SEAT_BODY(CoreAudioFilterRow);
    const bool custom = cx.at.ctx.audio->pump.filter_enable() == FilterEnable::On;
    return filter_.select(
        custom ? AudioFilterRows::Row::File : AudioFilterRows::Row::Enable,
        cx.at
    );
}

Transition CoreAudioFilterRow::step(CycleDir dir, const RowCx& cx) {
    TASTY_SEAT_BODY(CoreAudioFilterRow);
    filter_.step(AudioFilterRows::Row::Enable, dir, OsdTree::Hd, cx.at);
    return Transition{};
}

std::unique_ptr<IRow> status_setting_row(StatusSetting setting, const PageContext& ctx) {
    switch (setting) {
        case StatusSetting::FrontEndBackground:
            return std::make_unique<FrontEndBgRow>();
        case StatusSetting::Volume:
            if (ctx.audio)
                return std::make_unique<VolumeRow>();
            break;
        case StatusSetting::Mute:
            if (ctx.audio)
                return std::make_unique<MuteRow>();
            break;
        case StatusSetting::CoreVolume:
            if (ctx.audio)
                return std::make_unique<CoreVolumeRow>();
            break;
        case StatusSetting::CoreAudioFilter:
            if (ctx.audio)
                return std::make_unique<CoreAudioFilterRow>();
            break;
        case StatusSetting::kCount:
            break;
    }
    return nullptr;
}

}
