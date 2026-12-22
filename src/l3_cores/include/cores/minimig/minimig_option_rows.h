// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <span>
#include <string_view>

#include "cores/minimig/minimig_cd_units.h"
#include "cores/minimig/minimig_core.h"
#include "cores/minimig/minimig_hard_disks.h"
#include "cores/minimig/minimig_option_names.h"
#include "cores/minimig/minimig_options.h"
#include "cores/minimig/start_game.h"
#include "cores/option_row.h"
#include "proto/types.h"
#include "svc/nic_link.h"

namespace mister::cores::minimig {

inline constexpr proto::SubmenuNo kMainPage{0};
inline constexpr proto::SubmenuNo kSystemPage{1};
inline constexpr proto::SubmenuNo kDrivesPage{2};
inline constexpr proto::SubmenuNo kAvPage{3};
inline constexpr proto::SubmenuNo kPresetPage{4};
inline constexpr proto::SubmenuNo kMt32Page{5};

inline constexpr WordId kExtWord{1};

inline constexpr auto kEthernetNames = std::to_array<std::string_view>(
    {svc::nic_link_name(svc::NicLink::Off),
     svc::nic_link_name(svc::NicLink::Eth0),
     svc::nic_link_name(svc::NicLink::Eth1),
     svc::nic_link_name(svc::NicLink::Macvlan),
     svc::nic_link_name(svc::NicLink::Tap)}
);
static_assert(kEthernetNames.size() == svc::kNicLinks.size(), "a relinks_nic row names every link");

inline constexpr auto kMinimigOptionPages = std::to_array<std::string_view>(
    {"", "System", "Drives", "Audio & Video", "Load preset", "MT32-pi"}
);

[[nodiscard]] constexpr OptionRow minimig_preset(std::string_view label, MinimigOption o) noexcept {
    return OptionRow::action(label, kPresetPage, tag_of(o), {.core_act = true, .arms_reset = true});
}

[[nodiscard]] constexpr OptionRow minimig_mt32(
    std::string_view label,
    MinimigOption o,
    proto::BitField bits,
    std::span<const std::string_view> values,
    ChoiceCount choices = ChoiceCount::all()
) noexcept {
    return OptionRow::cycle(
        label,
        kMt32Page,
        tag_of(o),
        {.word = kExtWord, .bits = bits, .values = values, .choices = choices}
    );
}

[[nodiscard]] constexpr OptionRow minimig_image(
    std::string_view label,
    proto::SubmenuNo page,
    MinimigOption o,
    IoIndex slot
) noexcept {
    return OptionRow::file(label, page, tag_of(o), {.slot = slot, .browse_unmount = true});
}

[[nodiscard]] constexpr OptionRow minimig_cycle(
    std::string_view label,
    proto::SubmenuNo page,
    MinimigOption o,
    std::span<const std::string_view> values
) noexcept {
    return OptionRow::cycle(label, page, tag_of(o), {.values = values});
}

inline constexpr auto kMinimigOptionRows = std::to_array<OptionRow>({

    OptionRow::file(
        " df0: ",
        kMainPage,
        tag_of(MinimigOption::Floppy0),
        {.slot = IoIndex{0}, .ejects_on_select = true}
    ),
    OptionRow::file(
        " df1: ",
        kMainPage,
        tag_of(MinimigOption::Floppy1),
        {.slot = IoIndex{1}, .ejects_on_select = true}
    ),
    OptionRow::file(
        " df2: ",
        kMainPage,
        tag_of(MinimigOption::Floppy2),
        {.slot = IoIndex{2}, .ejects_on_select = true}
    ),
    OptionRow::file(
        " df3: ",
        kMainPage,
        tag_of(MinimigOption::Floppy3),
        {.slot = IoIndex{3}, .ejects_on_select = true}
    ),
    OptionRow::file(
        " Start CD32 Game",
        kMainPage,
        tag_of(MinimigOption::StartCd32),
        {.slot = kStartCd32Slot, .browse_unmount = true}
    ),
    OptionRow::file(
        " Start CDTV Game",
        kMainPage,
        tag_of(MinimigOption::StartCdtv),
        {.slot = kStartCdtvSlot, .browse_unmount = true}
    ),
    OptionRow::separator(kMainPage),
    minimig_cycle(" Joystick Swap:          ", kMainPage, MinimigOption::JoySwap, kJoySwapNames),
    OptionRow::separator(kMainPage),
    OptionRow::to(
        " CD & HDD",
        kMainPage,
        OptionTag{},
        {.link = OptionRow::Link::SubPage, .link_page = kDrivesPage}
    ),
    OptionRow::to(
        " System",
        kMainPage,
        OptionTag{},
        {.link = OptionRow::Link::SubPage, .link_page = kSystemPage}
    ),
    OptionRow::to(
        " Audio & Video",
        kMainPage,
        OptionTag{},
        {.link = OptionRow::Link::SubPage, .link_page = kAvPage}
    ),
    OptionRow::to(
        " MT32-pi",
        kMainPage,
        OptionTag{},
        {.link = OptionRow::Link::Mt32Pi, .link_page = kMt32Page}
    ),
    OptionRow::separator(kMainPage),
    OptionRow::to(
        " Save configuration",
        kMainPage,
        OptionTag{},
        {.link = OptionRow::Link::SaveConfig}
    ),
    OptionRow::to(
        " Load configuration",
        kMainPage,
        OptionTag{},
        {.link = OptionRow::Link::LoadConfig}
    ),
    OptionRow::to(
        " Load preset",
        kMainPage,
        OptionTag{},
        {.link = OptionRow::Link::SubPage, .link_page = kPresetPage}
    ),
    OptionRow::separator(kMainPage),
    OptionRow::action(" Reset", kMainPage, OptionTag{}, {.reset_act = OptionRow::ResetAct::Cold}),

    minimig_cycle(" CPU      : ", kSystemPage, MinimigOption::Cpu, kCpuNames),
    minimig_cycle(" D-Cache  : ", kSystemPage, MinimigOption::DCache, kOffOnNames),
    OptionRow::separator(kSystemPage),
    minimig_cycle(" Chipset  : ", kSystemPage, MinimigOption::Chipset, kChipsetNames),
    minimig_cycle(" ChipRAM  : ", kSystemPage, MinimigOption::ChipRam, kChipRamNames),
    minimig_cycle(" FastRAM  : ", kSystemPage, MinimigOption::FastRam, kFastRamNames),
    minimig_cycle(" SlowRAM  : ", kSystemPage, MinimigOption::SlowRam, kSlowRamNames),
    OptionRow::separator(kSystemPage),
    OptionRow::file(
        " ROM      : ",
        kSystemPage,
        tag_of(MinimigOption::Kickstart),
        {.slot = MinimigCore::kKickstartSlot}
    ),
    OptionRow::file(
        " Ext.ROM  : ",
        kSystemPage,
        tag_of(MinimigOption::ExtRom),
        {.slot = MinimigCore::kExtRomSlot, .browse_unmount = true}
    ),
    minimig_cycle(" HRTmon   : ", kSystemPage, MinimigOption::Hrtmon, kEnabledNames),
    OptionRow::separator(kSystemPage),
    minimig_cycle(" Joystick : ", kSystemPage, MinimigOption::JoyMode, kJoyModeNames),
    OptionRow::cycle(
        " Ethernet : ",
        kSystemPage,
        tag_of(MinimigOption::Ethernet),
        {.values = kEthernetNames, .relinks_nic = true}
    ),
    minimig_cycle(" FDD Turbo: ", kSystemPage, MinimigOption::FloppyTurbo, kOffOnNames),

    OptionRow::separator(kDrivesPage),
    minimig_cycle(" CD32 drive       : ", kDrivesPage, MinimigOption::Cd32Drive, kEnabledNames),
    minimig_image(" CD32 disc: ", kDrivesPage, MinimigOption::Cd32Image, kCd32Slot),
    OptionRow::separator(kDrivesPage),
    minimig_cycle(" CDTV drive       : ", kDrivesPage, MinimigOption::CdtvDrive, kEnabledNames),
    minimig_image(" CDTV disc: ", kDrivesPage, MinimigOption::CdtvImage, kCdtvSlot),
    minimig_cycle(" CD read speed    : ", kDrivesPage, MinimigOption::CdSpeed, kCdSpeedNames),
    OptionRow::separator(kDrivesPage),
    minimig_cycle(" IDE A600/A1200   : ", kDrivesPage, MinimigOption::IdeEnable, kEnabledNames),
    minimig_cycle(" Fast-IDE (68020) : ", kDrivesPage, MinimigOption::FastIde, kFastIdeNames),
    minimig_cycle(" \x1bPri. Master: ", kDrivesPage, MinimigOption::Unit0, kUnitNames),
    minimig_image(" Pri. Master file: ", kDrivesPage, MinimigOption::Hdf0, kHdfSlot0),
    minimig_cycle(" \x1bPri.  Slave: ", kDrivesPage, MinimigOption::Unit1, kUnitNames),
    minimig_image(" Pri.  Slave file: ", kDrivesPage, MinimigOption::Hdf1, kHdfSlot1),
    minimig_cycle(" \x1bSec. Master: ", kDrivesPage, MinimigOption::Unit2, kUnitNames),
    minimig_image(" Sec. Master file: ", kDrivesPage, MinimigOption::Hdf2, kHdfSlot2),
    minimig_cycle(" \x1bSec.  Slave: ", kDrivesPage, MinimigOption::Unit3, kUnitNames),
    minimig_image(" Sec.  Slave file: ", kDrivesPage, MinimigOption::Hdf3, kHdfSlot3),

    minimig_cycle(" TV Standard   : ", kAvPage, MinimigOption::TvStandard, kTvNames),
    OptionRow::separator(kAvPage),
    minimig_cycle(" Scandoubler FX: ", kAvPage, MinimigOption::Scandoubler, kScandoublerNames),
    minimig_cycle(" Video area by : ", kAvPage, MinimigOption::VideoArea, kVideoAreaNames),
    minimig_cycle(" Aspect Ratio  : ", kAvPage, MinimigOption::Aspect, kAspectNames),
    minimig_cycle(" Pixel Clock   : ", kAvPage, MinimigOption::PixelClock, kPixelClockNames),
    minimig_cycle(" Scaling       : ", kAvPage, MinimigOption::Scaling, kScalingNames),
    minimig_cycle(" RTG Upscaling : ", kAvPage, MinimigOption::RtgUpscale, kRtgNames),
    OptionRow::separator(kAvPage),
    minimig_cycle(" Stereo mix    : ", kAvPage, MinimigOption::StereoMix, kStereoNames),
    minimig_cycle(" Audio Filter  : ", kAvPage, MinimigOption::AudioFilter, kFilterNames),
    minimig_cycle(" Model         : ", kAvPage, MinimigOption::Model, kModelNames),
    minimig_cycle(" Paula Output  : ", kAvPage, MinimigOption::PaulaOutput, kPaulaNames),

    OptionRow::separator(kPresetPage),
    minimig_preset(" A500  OCS ChipRAM 512KB", MinimigOption::PresetA500),
    minimig_preset(" A600  ECS ChipRAM 1MB", MinimigOption::PresetA600),
    minimig_preset(" A1200 AGA ChipRAM 2MB", MinimigOption::PresetA1200),
    OptionRow::separator(kPresetPage),
    minimig_preset(" CDTV  ECS ChipRAM 1MB", MinimigOption::PresetCdtv),
    minimig_preset(" CD32  AGA ChipRAM 2MB", MinimigOption::PresetCd32),

    minimig_mt32(" Use MT32-pi: ", MinimigOption::Mt32Use, kMt32PiUseBits, kMt32PiUseNames),
    minimig_mt32(" Show Info: ", MinimigOption::Mt32Info, kMt32PiInfoBits, kMt32PiInfoNames),
    OptionRow::separator(kMt32Page),
    minimig_mt32(" Synth: ", MinimigOption::Mt32Synth, kMt32PiSynthBits, kMt32PiSynthNames),
    minimig_mt32(
        " Munt ROM: ",
        MinimigOption::Mt32Rom,
        kMt32PiRomBits,
        kMt32PiRomNames,
        kMt32PiRomReach
    ),
    minimig_mt32(" SoundFont: ", MinimigOption::Mt32Font, kMt32PiFontBits, kMt32PiFontNames),
    OptionRow::separator(kMt32Page),
    OptionRow::action(
        " Reset Hanging Notes",
        kMt32Page,
        tag_of(MinimigOption::Mt32Notes),
        {.core_act = true}
    ),
});

}
