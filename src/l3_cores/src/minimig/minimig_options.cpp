// SPDX-License-Identifier: GPL-3.0-or-later
#include "cores/minimig/minimig_options.h"

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <utility>

#include "cores/minimig/minimig_cd_units.h"
#include "cores/minimig/minimig_config_layout.h"
#include "cores/minimig/minimig_option_names.h"
#include "hal/link_halves.h"
#include "infra/ascii.h"
#include "infra/byte_count.h"
#include "infra/indexed_array.h"
#include "infra/indexed_span.h"
#include "infra/span_cut.h"
#include "proto/drive_speed.h"
#include "proto/status_word.h"
#include "svc/nic_link.h"

namespace mister::cores::minimig {

namespace {

using C = MinimigConfig;
using D = MinimigConfig::Drive;
using Ext = ExtCfgWord;

constexpr std::array kCpuRing{
    C::CpuModel::M68000,
    C::CpuModel::M68010,
    C::CpuModel::Ec020,
    C::CpuModel::M68020Max,
    C::CpuModel::Ec030At40,
    C::CpuModel::Ec030At50,
    C::CpuModel::Ec030Max,
    C::CpuModel::M68030At40,
    C::CpuModel::M68030At50,
    C::CpuModel::M68030Max
};
constexpr std::array kChipsetRing{
    C::ChipsetModel::OcsA500,
    C::ChipsetModel::OcsA1000,
    C::ChipsetModel::Ecs,
    C::ChipsetModel::Aga
};
constexpr std::array kChipRams{C::ChipRam::K512, C::ChipRam::M1, C::ChipRam::M1_5, C::ChipRam::M2};
constexpr std::array
    kSlowRams{C::SlowRam::None, C::SlowRam::K512, C::SlowRam::M1, C::SlowRam::M1_5};
constexpr std::array kFastRams{
    C::FastRam::None,
    C::FastRam::M2,
    C::FastRam::M4,
    C::FastRam::M8,
    C::FastRam::Big4,
    C::FastRam::Big5,
    C::FastRam::Big6,
    C::FastRam::Big7
};
constexpr std::array kUserPorts{
    C::UserPort::Mt32Pi,
    C::UserPort::MisterFloppy,
    C::UserPort::Snac1,
    C::UserPort::Snac2
};
constexpr std::array kSnacAutofires{
    C::SnacAutofire::Off,
    C::SnacAutofire::Slow,
    C::SnacAutofire::Fast
};
constexpr std::array kDriveVolumes{
    ExtCfgWord::DriveVolume::Off,
    ExtCfgWord::DriveVolume::Quiet,
    ExtCfgWord::DriveVolume::Normal,
    ExtCfgWord::DriveVolume::Loud
};
constexpr std::string_view kNoDriveSounds = "No file";
constexpr std::array kCartridges{
    C::Cartridge::Off,
    C::Cartridge::Hrtmon,
    C::Cartridge::ActionReplay
};
constexpr std::array
    kJoyModes{C::JoyMode::Digital, C::JoyMode::Analog, C::JoyMode::Cd32, C::JoyMode::Analog3};
constexpr std::array kUnitModes{C::UnitMode::Off, C::UnitMode::Fixed, C::UnitMode::Removable};
constexpr std::array kScandoublers{
    C::Scandoubler::Off,
    C::Scandoubler::Hq2x,
    C::Scandoubler::Crt25,
    C::Scandoubler::Crt50,
    C::Scandoubler::Crt75,
    C::Scandoubler::Fx5,
    C::Scandoubler::Fx6,
    C::Scandoubler::Fx7
};
constexpr std::array
    kAspects{C::Aspect::Original, C::Aspect::FullScreen, C::Aspect::Arc1, C::Aspect::Arc2};
constexpr std::array kStereoMixes{
    C::StereoMix::Mix0,
    C::StereoMix::Mix25,
    C::StereoMix::Mix50,
    C::StereoMix::Mix100
};
constexpr std::array kScalings{
    Ext::Scaling::Normal,
    Ext::Scaling::VInteger,
    Ext::Scaling::HvIntegerLess,
    Ext::Scaling::HvIntegerMore,
    Ext::Scaling::HvInteger,
    Ext::Scaling::Code5,
    Ext::Scaling::Code6,
    Ext::Scaling::Code7
};
constexpr std::array kFilterRing{
    Ext::AudioFilter::Auto,
    Ext::AudioFilter::Off,
    Ext::AudioFilter::On
};
constexpr std::array kCdSpeeds{
    proto::DriveSpeed::Original,
    proto::DriveSpeed::Double,
    proto::DriveSpeed::Quad,
    proto::DriveSpeed::Max
};
static_assert(kCdSpeeds.size() == kCdSpeedNames.size());

static_assert(
    kCpuRing.size() == kCpuNames.size()
    && kChipsetRing.size() == kChipsetNames.size()
    && kChipRams.size() == kChipRamNames.size()
    && kSlowRams.size() == kSlowRamNames.size()
    && kFastRams.size() >= kFastRamNames.size()
    && kJoyModes.size() >= kJoyModeNames.size()
    && kUnitModes.size() == kUnitNames.size()
    && kCartridges.size() == kCartridgeNames.size()
    && kUserPorts.size() == kUserPortNames.size()
    && kSnacAutofires.size() == kSnacAutofireNames.size()
    && kDriveVolumes.size() == kDriveSoundNames.size()
    && kScandoublers.size() >= kScandoublerNames.size()
    && kAspects.size() == kAspectNames.size()
    && kStereoMixes.size() == kStereoNames.size()
    && kScalings.size() >= kScalingNames.size()
    && kFilterRing.size() == kFilterNames.size()
);

constexpr proto::FieldCount kNarrowFastReach{4};
constexpr auto kFastReach = proto::FieldCount::saturating(kFastRamNames.size());
constexpr std::string_view kNoExtRom = "<none>";
constexpr infra::ByteCount kRomNameChars{20};

constexpr infra::ByteCount kImageNameChars{25};
constexpr std::string_view kNotSelected = "** not selected **";

constexpr std::array<std::string_view, 4>
    kCardHomes{"cifs/games/Amiga/", "cifs/Amiga/", "games/Amiga/", "Amiga/"};
constexpr std::string_view kHomeDir = "/Amiga/";

template <class T, std::size_t N>
[[nodiscard]] constexpr proto::FieldValue place_of(const std::array<T, N>& ring, T value) noexcept {
    constexpr auto kPlaces = proto::FieldCount::saturating(N);
    proto::FieldValue at{};
    for (const T& code : ring) {
        if (code == value)
            return at;
        at = at.cycled_forward(kPlaces);
    }
    return proto::FieldValue{};
}

template <class T, std::size_t N>
[[nodiscard]] constexpr T code_at(const std::array<T, N>& ring, proto::FieldValue place) noexcept {
    return infra::at_index(ring, place);
}

[[nodiscard]] constexpr std::optional<C::Preset> preset_of(MinimigOption o) noexcept {
    if (o == MinimigOption::PresetA500)
        return C::Preset::A500;
    if (o == MinimigOption::PresetA600)
        return C::Preset::A600;
    if (o == MinimigOption::PresetA1200)
        return C::Preset::A1200;
    if (o == MinimigOption::PresetCd32)
        return C::Preset::Cd32;
    if (o == MinimigOption::PresetCdtv)
        return C::Preset::Cdtv;
    return std::nullopt;
}

[[nodiscard]] constexpr bool is_cd_preset(MinimigOption o) noexcept {
    return o == MinimigOption::PresetCdtv || o == MinimigOption::PresetCd32;
}

[[nodiscard]] constexpr bool is_start_game(MinimigOption o) noexcept {
    return o == MinimigOption::StartCd32 || o == MinimigOption::StartCdtv;
}

[[nodiscard]] constexpr bool is_mt32(MinimigOption o) noexcept {
    return o == MinimigOption::Mt32Use
        || o == MinimigOption::Mt32Info
        || o == MinimigOption::Mt32Synth
        || o == MinimigOption::Mt32Rom
        || o == MinimigOption::Mt32Font;
}

[[nodiscard]] constexpr std::optional<D> drive_of(MinimigOption o) noexcept {
    if (o == MinimigOption::Hdf0)
        return D::Ide0;
    if (o == MinimigOption::Hdf1)
        return D::Ide1;
    if (o == MinimigOption::Hdf2)
        return D::Ide2;
    if (o == MinimigOption::Hdf3)
        return D::Ide3;
    if (o == MinimigOption::Cd32Drive || o == MinimigOption::Cd32Image)
        return D::Cd32;
    if (o == MinimigOption::CdtvDrive || o == MinimigOption::CdtvImage)
        return D::Cdtv;
    return std::nullopt;
}

void set_nic_link(C& cfg, svc::NicLink link) noexcept {
    infra::affine::from(std::span<std::byte>{cfg.image}, mm_cfg::kNicMode)[0] = svc::nic_link_byte(
        link
    );
}

[[nodiscard]] Ext ext_of(const proto::StatusWord& word) noexcept {
    return Ext::of(hal::LinkHalves{word.words[0], word.words[1]});
}

[[nodiscard]] std::string_view shown_path(std::string_view path, infra::ByteCount chars) noexcept {
    if (path.starts_with('/')) {
        if (const auto at = infra::ifind(path, kHomeDir))
            path = at->tail_of(path).substr(kHomeDir.size());
        return infra::affine::first_clamped(path, chars);
    }
    for (const std::string_view home : kCardHomes) {
        if (!infra::istarts_with(path, home))
            continue;
        path.remove_prefix(home.size());
        break;
    }
    return infra::affine::first_clamped(path, chars);
}

[[nodiscard]] std::string_view rom_name(std::string_view path) noexcept {
    return shown_path(path, kRomNameChars);
}

[[nodiscard]] constexpr D unit_of(MinimigOption o) noexcept {
    if (o == MinimigOption::Unit1)
        return D::Ide1;
    if (o == MinimigOption::Unit2)
        return D::Ide2;
    if (o == MinimigOption::Unit3)
        return D::Ide3;
    return D::Ide0;
}

[[nodiscard]] constexpr bool is_unit(MinimigOption o) noexcept {
    return o == MinimigOption::Unit0
        || o == MinimigOption::Unit1
        || o == MinimigOption::Unit2
        || o == MinimigOption::Unit3;
}

}

std::optional<proto::FieldValue> MinimigOptions::current_(
    MinimigOption o,
    const MinimigConfig& cfg
) const noexcept {
    const ExtCfgWord ext = cfg.ext_cfg();
    switch (o) {
        case MinimigOption::JoySwap:
            return proto::FieldValue::flag(cfg.joy_swap());
        case MinimigOption::Cpu:
            return place_of(kCpuRing, cfg.cpu_model());
        case MinimigOption::DCache:
            return proto::FieldValue::flag(cfg.dcache());
        case MinimigOption::Chipset:
            return place_of(kChipsetRing, cfg.chipset_model());
        case MinimigOption::ChipRam:
            return place_of(kChipRams, cfg.chip_ram());
        case MinimigOption::FastRam:
            return place_of(kFastRams, cfg.fast_ram());
        case MinimigOption::SlowRam:
            return place_of(kSlowRams, cfg.slow_ram());
        case MinimigOption::Hrtmon:
            return place_of(kCartridges, cfg.cartridge());
        case MinimigOption::UserPort:
            return place_of(kUserPorts, cfg.user_port());
        case MinimigOption::SnacAutofire:
            return place_of(kSnacAutofires, cfg.snac_autofire());
        case MinimigOption::DriveSounds:
            return place_of(kDriveVolumes, ext.drive_volume());
        case MinimigOption::JoyMode:
            return place_of(kJoyModes, cfg.joy_mode());
        case MinimigOption::FloppyTurbo:
            return proto::FieldValue::flag(cfg.floppy_turbo());
        case MinimigOption::IdeEnable:
            return proto::FieldValue::flag(cfg.ide_enabled());
        case MinimigOption::FastIde:
            return proto::FieldValue::flag(cfg.ide_slow());
        case MinimigOption::Unit0:
        case MinimigOption::Unit1:
        case MinimigOption::Unit2:
        case MinimigOption::Unit3:
            return place_of(kUnitModes, cfg.unit_mode(unit_of(o)));
        case MinimigOption::Cd32Drive:
            return proto::FieldValue::flag(cfg.unit_mode(D::Cd32) != C::UnitMode::Off);
        case MinimigOption::CdtvDrive:
            return proto::FieldValue::flag(cfg.unit_mode(D::Cdtv) != C::UnitMode::Off);
        case MinimigOption::CdSpeed:
            return place_of(kCdSpeeds, ext.cd_speed());
        case MinimigOption::Ethernet:
            return place_of(svc::kNicLinks, cfg.nic_link());
        case MinimigOption::TvStandard:
            return proto::FieldValue::flag(cfg.ntsc());
        case MinimigOption::Scandoubler:
            return place_of(kScandoublers, cfg.scandoubler());
        case MinimigOption::VideoArea:
            return proto::FieldValue::flag(cfg.blank_plus());
        case MinimigOption::Aspect:
            return place_of(kAspects, cfg.aspect());
        case MinimigOption::PixelClock:
            return proto::FieldValue::flag(ext.pixel_adaptive());
        case MinimigOption::Scaling:
            return place_of(kScalings, ext.scaling());
        case MinimigOption::RtgUpscale:
            return proto::FieldValue::flag(ext.rtg_integer());
        case MinimigOption::StereoMix:
            return place_of(kStereoMixes, cfg.stereo_mix());
        case MinimigOption::AudioFilter:
            return place_of(kFilterRing, ext.filter());
        case MinimigOption::Model:
            return proto::FieldValue::flag(ext.model_1200());
        case MinimigOption::PaulaOutput:
            return proto::FieldValue::flag(ext.paula_pwm());
        case MinimigOption::None:
        case MinimigOption::Kickstart:
        case MinimigOption::ExtRom:
        case MinimigOption::PresetA500:
        case MinimigOption::PresetA600:
        case MinimigOption::PresetA1200:
        case MinimigOption::Floppy0:
        case MinimigOption::Floppy1:
        case MinimigOption::Floppy2:
        case MinimigOption::Floppy3:
        case MinimigOption::StartCd32:
        case MinimigOption::StartCdtv:
        case MinimigOption::Cd32Image:
        case MinimigOption::CdtvImage:
        case MinimigOption::Hdf0:
        case MinimigOption::Hdf1:
        case MinimigOption::Hdf2:
        case MinimigOption::Hdf3:
        case MinimigOption::PresetCdtv:
        case MinimigOption::PresetCd32:
        case MinimigOption::Mt32Use:
        case MinimigOption::Mt32Info:
        case MinimigOption::Mt32Synth:
        case MinimigOption::Mt32Rom:
        case MinimigOption::Mt32Font:
        case MinimigOption::Mt32Notes:
        case MinimigOption::kCount:
            break;
    }
    return std::nullopt;
}

bool MinimigOptions::dimmed_(MinimigOption o, const MinimigConfig& cfg) const noexcept {
    if (o == MinimigOption::SnacAutofire)
        return !snac_(cfg);
    if (o == MinimigOption::DriveSounds)
        return sounds_ == cores::minimig::DriveSounds::Absent;
    if (o == MinimigOption::DCache)
        return !cfg.cpu_wide();
    if (o == MinimigOption::FastIde)
        return !cfg.ide_enabled() || !cfg.cpu_wide();
    if (is_unit(o))
        return !cfg.ide_enabled();
    if (is_cd_preset(o) || is_start_game(o))
        return !cd_hardware_;
    if (o == MinimigOption::CdSpeed)
        return cfg.unit_mode(D::Cd32) == C::UnitMode::Off
            && cfg.unit_mode(D::Cdtv) == C::UnitMode::Off;
    if (o == MinimigOption::Cd32Image)
        return cfg.unit_mode(D::Cd32) == C::UnitMode::Off;
    if (o == MinimigOption::CdtvImage)
        return cfg.unit_mode(D::Cdtv) == C::UnitMode::Off;
    if (const std::optional<D> unit = drive_of(o); unit && *unit <= D::Ide3) {
        return !cfg.ide_enabled() || cfg.unit_mode(*unit) == C::UnitMode::Off;
    }
    return false;
}

bool MinimigOptions::snac_(const MinimigConfig& cfg) noexcept {
    return cfg.user_port() == C::UserPort::Snac1 || cfg.user_port() == C::UserPort::Snac2;
}

OptionRowView MinimigOptions::view(proto::OptionRowIndex index, const MinimigConfig& cfg) noexcept {
    const infra::IndexedSpan<const OptionRow, proto::OptionRowIndex> rows{rows_};
    const auto found = rows.find(index);
    if (!found)
        return {};
    const auto o = option_of(found->id);
    if (!o)
        return {};
    if (*o == MinimigOption::Kickstart || *o == MinimigOption::ExtRom) {
        const std::string_view path = *o == MinimigOption::Kickstart ? cfg.kickstart()
                                                                     : cfg.ext_rom();
        (void)text_.assign(
            path.empty() && *o == MinimigOption::ExtRom ? kNoExtRom : rom_name(path)
        );
        return OptionRowView{
            .current = path.empty() ? std::uint8_t{0} : std::uint8_t{1},
            .dimmed = false,
            .text = text_.view()
        };
    }
    if (drive_of(*o) && found->file_arm() != nullptr)
        return image_view_(*o, cfg);
    if (is_cd_preset(*o) || is_start_game(*o))
        return OptionRowView{.dimmed = !cd_hardware_};
    if (*o == MinimigOption::DriveSounds && dimmed_(*o, cfg))
        return OptionRowView{.dimmed = true, .text = kNoDriveSounds};

    if (*o == MinimigOption::SnacAutofire && !snac_(cfg))
        return OptionRowView{.dimmed = true, .skipped = true, .bare = true};
    const OptionRow::CycleArm* cycle = found->cycle_arm();
    if (cycle != nullptr && is_mt32(*o))
        return mt32_view_(*cycle, cfg);
    const std::optional<proto::FieldValue> cur = current_(*o, cfg);
    if (cycle == nullptr || !cur)
        return {};
    (void)text_.assign(shown_(*o, *cycle, *cur, cfg));
    OptionRowView view = OptionRowView::cycle(*cur, text_.view());
    view.dimmed = dimmed_(*o, cfg);
    return view;
}

OptionRowView MinimigOptions::image_view_(MinimigOption o, const MinimigConfig& cfg) noexcept {
    const std::optional<D> unit = drive_of(o);
    if (!unit)
        return {};
    const std::string_view path = cfg.drive_image(*unit);
    (void)text_.assign(path.empty() ? kNotSelected : shown_path(path, kImageNameChars));

    const bool tray = *unit <= D::Ide3 && cfg.unit_mode(*unit) == C::UnitMode::Removable;
    return OptionRowView{
        .current = path.empty() ? std::uint8_t{0} : std::uint8_t{1},
        .dimmed = dimmed_(o, cfg),
        .text = text_.view(),
        .extensions = tray ? kDiscExtensions : std::string_view{}
    };
}

OptionRowView MinimigOptions::mt32_view_(
    const OptionRow::CycleArm& cycle,
    const MinimigConfig& cfg
) noexcept {
    const proto::FieldValue cur = cycle.bits.read(proto::StatusWord::of(cfg.ext_cfg().halves()));
    (void)text_.assign(cycle.value_name(cur));
    return OptionRowView::cycle(cur, text_.view());
}

std::string_view MinimigOptions::shown_(
    MinimigOption o,
    const OptionRow::CycleArm& cycle,
    proto::FieldValue place,
    const MinimigConfig& cfg
) const noexcept {
    if (o == MinimigOption::Chipset)
        return cfg.chipset_name();
    if (o == MinimigOption::FastRam)
        return cfg.fast_ram_label();
    if (o == MinimigOption::JoyMode)
        return cfg.joy_mode_name();
    if (o == MinimigOption::Scaling)
        return cfg.ext_cfg().scaling_name();

    if (o == MinimigOption::Aspect)
        return {};
    return cycle.value_name(place);
}

Ex<void> MinimigOptions::set(
    proto::OptionRowIndex index,
    proto::FieldValue choice,
    MinimigConfig& cfg,
    const FrameLane& frames
) {
    const infra::IndexedSpan<const OptionRow, proto::OptionRowIndex> rows{rows_};
    const auto found = rows.find(index);
    if (!found)
        return std::unexpected(index.refusal(Errc::slot_range, ERR_SITE()));
    const auto o = option_of(found->id);
    if (!o)
        return std::unexpected(index.refusal(Errc::slot_range, ERR_SITE()));
    if (const OptionRow::ActionArm* act = found->action_arm(); act != nullptr && act->core_act) {
        if (*o == MinimigOption::Mt32Notes)
            return pulse_mt32_notes_(cfg, frames);
        if (is_cd_preset(*o) && !cd_hardware_)
            return {};
        return apply_preset_(*o, cfg);
    }
    const OptionRow::CycleArm* cycle = found->cycle_arm();
    if (cycle != nullptr && is_mt32(*o)) {
        if (!choice.within(cycle->choice_count()))
            return std::unexpected(index.refusal(Errc::slot_range, ERR_SITE()));
        return set_mt32_(*cycle, choice, cfg, frames);
    }
    if (cycle == nullptr || !current_(*o, cfg) || !choice.within(cycle->choice_count())) {
        return std::unexpected(index.refusal(Errc::slot_range, ERR_SITE()));
    }
    if (dimmed_(*o, cfg))
        return {};
    return assign_(*o, choice, cfg, frames);
}

Ex<void> MinimigOptions::apply_drives(
    DriveCount drives,
    MinimigConfig& cfg,
    const FrameLane& frames
) {
    cfg.set_floppy_drives(drives);
    return send_(frames, FrameOp::Floppy, cfg.floppy_word());
}

std::optional<MinimigConfig::Drive> MinimigOptions::cd_switch(
    proto::OptionRowIndex row
) const noexcept {
    const infra::IndexedSpan<const OptionRow, proto::OptionRowIndex> rows{rows_};
    const auto found = rows.find(row);
    if (!found)
        return std::nullopt;
    if (found->id == tag_of(MinimigOption::Cd32Drive))
        return D::Cd32;
    if (found->id == tag_of(MinimigOption::CdtvDrive))
        return D::Cdtv;
    return std::nullopt;
}

Ex<void> MinimigOptions::apply_preset_(MinimigOption o, MinimigConfig& cfg) {
    const std::optional<MinimigConfig::Preset> preset = preset_of(o);
    if (!preset)
        return std::unexpected(tag_of(o).refusal(Errc::slot_range, ERR_SITE()));
    cfg.apply(*preset);
    return {};
}

Ex<void> MinimigOptions::set_mt32_(
    const OptionRow::CycleArm& cycle,
    proto::FieldValue choice,
    MinimigConfig& cfg,
    const FrameLane& frames
) {
    const proto::StatusWord next = cycle.bits.write(
        proto::StatusWord::of(cfg.ext_cfg().halves()),
        choice
    );
    return set_ext_(ext_of(next), cfg, frames);
}

Ex<void> MinimigOptions::pulse_mt32_notes_(MinimigConfig& cfg, const FrameLane& frames) {
    const proto::StatusWord word = proto::StatusWord::of(cfg.ext_cfg().halves());
    const proto::StatusWord raised = kMt32PiNotesBits.write(word, proto::FieldValue::flag(true));
    if (auto sent = set_ext_(ext_of(raised), cfg, frames); !sent)
        return sent;
    return set_ext_(
        ext_of(kMt32PiNotesBits.write(word, proto::FieldValue::flag(false))),
        cfg,
        frames
    );
}

Ex<void> MinimigOptions::assign_(
    MinimigOption o,
    proto::FieldValue choice,
    MinimigConfig& cfg,
    const FrameLane& frames
) {
    const bool on = choice != proto::FieldValue{};
    const ExtCfgWord ext = cfg.ext_cfg();
    switch (o) {
        case MinimigOption::JoySwap:
            cfg.set_joy_swap(on);
            return send_(frames, FrameOp::Joy, cfg.joy_swap_word());
        case MinimigOption::Cpu:
            cfg.set_cpu_model(code_at(kCpuRing, choice));
            return send_(frames, FrameOp::Cpu, cfg.cpu_word());
        case MinimigOption::DCache:
            cfg.set_dcache(on);
            return send_(frames, FrameOp::Cpu, cfg.cpu_word());
        case MinimigOption::Chipset:
            cfg.set_chipset_model(code_at(kChipsetRing, choice));
            return send_(frames, FrameOp::Chipset, cfg.chipset_word());
        case MinimigOption::ChipRam:
            cfg.set_chip_ram(code_at(kChipRams, choice));
            return {};
        case MinimigOption::FastRam: {

            const proto::FieldValue was = place_of(kFastRams, cfg.fast_ram());
            const bool forward = choice == was.cycled_forward(kFastReach);
            C::FastRam next = code_at(kFastRams, choice);
            if (!cfg.big_fast_ram() && !choice.within(kNarrowFastReach))
                next = forward ? C::FastRam::None : C::FastRam::M8;
            cfg.set_fast_ram(next);
            return {};
        }
        case MinimigOption::SlowRam:
            cfg.set_slow_ram(code_at(kSlowRams, choice));
            return {};
        case MinimigOption::Hrtmon:
            cfg.set_cartridge(code_at(kCartridges, choice));
            return {};
        case MinimigOption::UserPort:
            cfg.set_user_port(code_at(kUserPorts, choice));
            return send_(frames, FrameOp::UserPort, cfg.user_port_word());
        case MinimigOption::DriveSounds:
            return set_ext_(ext.with_drive_volume(code_at(kDriveVolumes, choice)), cfg, frames);
        case MinimigOption::SnacAutofire:
            cfg.set_snac_autofire(code_at(kSnacAutofires, choice));
            return send_(frames, FrameOp::UserPort, cfg.user_port_word());
        case MinimigOption::JoyMode:
            cfg.set_joy_mode(code_at(kJoyModes, choice));
            return send_(frames, FrameOp::Joy, cfg.joy_mode_word());
        case MinimigOption::FloppyTurbo:
            cfg.set_floppy_turbo(on);
            return send_(frames, FrameOp::Floppy, cfg.floppy_word());
        case MinimigOption::IdeEnable:
            cfg.set_ide_enabled(on);
            return {};
        case MinimigOption::FastIde:
            cfg.set_ide_slow(on);
            return {};
        case MinimigOption::Unit0:
        case MinimigOption::Unit1:
        case MinimigOption::Unit2:
        case MinimigOption::Unit3:
            cfg.set_unit_mode(unit_of(o), code_at(kUnitModes, choice));
            return {};
        case MinimigOption::Cd32Drive:
            cfg.set_unit_mode(D::Cd32, on ? C::UnitMode::Fixed : C::UnitMode::Off);
            return {};
        case MinimigOption::CdtvDrive:
            cfg.set_unit_mode(D::Cdtv, on ? C::UnitMode::Fixed : C::UnitMode::Off);
            return {};
        case MinimigOption::Ethernet:
            set_nic_link(cfg, svc::nic_link_at(choice));
            return {};
        case MinimigOption::TvStandard:
            cfg.set_ntsc(on);
            return send_(frames, FrameOp::Chipset, cfg.chipset_word());
        case MinimigOption::Scandoubler:
            cfg.set_scandoubler(code_at(kScandoublers, choice));
            return send_(frames, FrameOp::Video, cfg.video_word());
        case MinimigOption::VideoArea:
            cfg.set_blank_plus(on);
            return send_(frames, FrameOp::Video, cfg.video_word());
        case MinimigOption::Aspect:
            cfg.set_aspect(code_at(kAspects, choice));
            return send_(frames, FrameOp::Video, cfg.video_word());
        case MinimigOption::PixelClock:
            return set_ext_(ext.with_pixel_adaptive(on), cfg, frames);
        case MinimigOption::Scaling:
            return set_ext_(ext.with_scaling(code_at(kScalings, choice)), cfg, frames);
        case MinimigOption::RtgUpscale:
            return set_ext_(ext.with_rtg_integer(on), cfg, frames);
        case MinimigOption::StereoMix:
            cfg.set_stereo_mix(code_at(kStereoMixes, choice));
            return send_(frames, FrameOp::Audio, cfg.audio_word());
        case MinimigOption::AudioFilter:
            return set_ext_(ext.with_filter(code_at(kFilterRing, choice)), cfg, frames);
        case MinimigOption::Model:
            return set_ext_(ext.with_model_1200(on), cfg, frames);
        case MinimigOption::CdSpeed:
            return set_ext_(ext.with_cd_speed(code_at(kCdSpeeds, choice)), cfg, frames);
        case MinimigOption::PaulaOutput:
            return set_ext_(ext.with_paula_pwm(on), cfg, frames);
        case MinimigOption::None:
        case MinimigOption::Kickstart:
        case MinimigOption::ExtRom:
        case MinimigOption::PresetA500:
        case MinimigOption::PresetA600:
        case MinimigOption::PresetA1200:
        case MinimigOption::Floppy0:
        case MinimigOption::Floppy1:
        case MinimigOption::Floppy2:
        case MinimigOption::Floppy3:
        case MinimigOption::StartCd32:
        case MinimigOption::StartCdtv:
        case MinimigOption::Cd32Image:
        case MinimigOption::CdtvImage:
        case MinimigOption::Hdf0:
        case MinimigOption::Hdf1:
        case MinimigOption::Hdf2:
        case MinimigOption::Hdf3:
        case MinimigOption::PresetCdtv:
        case MinimigOption::PresetCd32:
        case MinimigOption::Mt32Use:
        case MinimigOption::Mt32Info:
        case MinimigOption::Mt32Synth:
        case MinimigOption::Mt32Rom:
        case MinimigOption::Mt32Font:
        case MinimigOption::Mt32Notes:
        case MinimigOption::kCount:
            break;
    }
    return std::unexpected(tag_of(o).refusal(Errc::slot_range, ERR_SITE()));
}

Ex<void> MinimigOptions::send_(const FrameLane& frames, FrameOp op, hal::LinkWord parm) {
    std::array<std::uint8_t, 2 * sizeof(hal::LinkWord)> bytes{};
    word(op).store_le(std::span(bytes).first<sizeof(hal::LinkWord)>());
    parm.store_le(std::span(bytes).last<sizeof(hal::LinkWord)>());
    return frames.write(bytes);
}

Ex<void> MinimigOptions::set_ext_(ExtCfgWord next, MinimigConfig& cfg, const FrameLane& frames) {
    cfg.set_ext_cfg(next);
    return send_ext_(cfg, frames);
}

Ex<void> MinimigOptions::send_ext_(const MinimigConfig& cfg, const FrameLane& frames) {
    const hal::LinkHalves halves = cfg.ext_cfg().to_core(sounds_).halves();
    std::array<std::uint8_t, 5 * sizeof(hal::LinkWord)> bytes{};
    const std::span<std::uint8_t> out{bytes};
    word(FrameOp::Status).store_le(out.first<sizeof(hal::LinkWord)>());
    halves.low.store_le(out.subspan<3 * sizeof(hal::LinkWord), sizeof(hal::LinkWord)>());
    halves.high.store_le(out.subspan<4 * sizeof(hal::LinkWord), sizeof(hal::LinkWord)>());
    return frames.write(bytes);
}

}
