// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "cores/minimig/drive_count.h"
#include "cores/minimig/io_frame_sink.h"
#include "cores/minimig/io_frame_sink_op.h"
#include "cores/minimig/minimig_config.h"
#include "cores/option_row.h"
#include "cores/option_row_view.h"
#include "cores/types.h"
#include "hal/types.h"
#include "infra/error.h"
#include "infra/fixed_str.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/link/wire.h"
#include "proto/types.h"

namespace mister::cores::minimig {

enum class MinimigOption : std::uint8_t {
    None = 0,
    JoySwap,
    Cpu,
    DCache,
    Chipset,
    ChipRam,
    FastRam,
    SlowRam,
    Kickstart,
    ExtRom,
    Hrtmon,
    JoyMode,
    FloppyTurbo,
    IdeEnable,
    FastIde,
    Unit0,
    Unit1,
    Unit2,
    Unit3,
    TvStandard,
    Scandoubler,
    VideoArea,
    Aspect,
    PixelClock,
    Scaling,
    RtgUpscale,
    StereoMix,
    AudioFilter,
    Model,
    PaulaOutput,
    PresetA500,
    PresetA600,
    PresetA1200,

    Floppy0,
    Floppy1,
    Floppy2,
    Floppy3,
    StartCd32,
    StartCdtv,
    Cd32Drive,
    Cd32Image,
    CdtvDrive,
    CdtvImage,
    CdSpeed,
    Hdf0,
    Hdf1,
    Hdf2,
    Hdf3,
    Ethernet,
    PresetCdtv,
    PresetCd32,
    Mt32Use,
    Mt32Info,
    Mt32Synth,
    Mt32Rom,
    Mt32Font,
    Mt32Notes,
    UserPort,
    SnacAutofire,
    DriveSounds,
    kCount,
};

[[nodiscard]] constexpr OptionTag tag_of(MinimigOption o) noexcept {
    return OptionTag{static_cast<std::uint8_t>(o)};
}

[[nodiscard]] constexpr std::optional<MinimigOption> option_of(OptionTag id) noexcept {
    if (id.v >= static_cast<std::uint8_t>(MinimigOption::kCount))
        return std::nullopt;
    return static_cast<MinimigOption>(id.v);
}

class MinimigOptions {
    TASTY_SEAT_RESIDENT(RT);

public:
    explicit MinimigOptions(std::span<const OptionRow> rows) noexcept : rows_(rows) {}

    [[nodiscard]] OptionRowView view(proto::OptionRowIndex row, const MinimigConfig& cfg) noexcept;
    [[nodiscard]] Ex<void> set(
        proto::OptionRowIndex row,
        proto::FieldValue choice,
        MinimigConfig& cfg,
        const FrameLane& frames
    );

    void set_cd_hardware(bool present) noexcept { cd_hardware_ = present; }

    void set_drive_sounds(cores::minimig::DriveSounds sounds) noexcept { sounds_ = sounds; }

    [[nodiscard]] bool cd_hardware() const noexcept { return cd_hardware_; }

    [[nodiscard]] Ex<void> apply_drives(
        DriveCount drives,
        MinimigConfig& cfg,
        const FrameLane& frames
    );

    [[nodiscard]] std::optional<MinimigConfig::Drive> cd_switch(
        proto::OptionRowIndex row
    ) const noexcept;

private:
    [[nodiscard]] std::optional<proto::FieldValue> current_(
        MinimigOption o,
        const MinimigConfig& cfg
    ) const noexcept;

    [[nodiscard]] bool dimmed_(MinimigOption o, const MinimigConfig& cfg) const noexcept;

    [[nodiscard]] static bool snac_(const MinimigConfig& cfg) noexcept;

    [[nodiscard]] std::string_view shown_(
        MinimigOption o,
        const OptionRow::CycleArm& cycle,
        proto::FieldValue place,
        const MinimigConfig& cfg
    ) const noexcept;
    [[nodiscard]] Ex<void> assign_(
        MinimigOption o,
        proto::FieldValue choice,
        MinimigConfig& cfg,
        const FrameLane& frames
    );
    [[nodiscard]] Ex<void> apply_preset_(MinimigOption o, MinimigConfig& cfg);

    [[nodiscard]] OptionRowView mt32_view_(
        const OptionRow::CycleArm& cycle,
        const MinimigConfig& cfg
    ) noexcept;
    [[nodiscard]] Ex<void> set_mt32_(
        const OptionRow::CycleArm& cycle,
        proto::FieldValue choice,
        MinimigConfig& cfg,
        const FrameLane& frames
    );

    [[nodiscard]] Ex<void> pulse_mt32_notes_(MinimigConfig& cfg, const FrameLane& frames);

    [[nodiscard]] OptionRowView image_view_(MinimigOption o, const MinimigConfig& cfg) noexcept;
    [[nodiscard]] Ex<void> send_(const FrameLane& frames, FrameOp op, hal::LinkWord parm);
    [[nodiscard]] Ex<void> set_ext_(ExtCfgWord next, MinimigConfig& cfg, const FrameLane& frames);
    [[nodiscard]] Ex<void> send_ext_(const MinimigConfig& cfg, const FrameLane& frames);

    std::span<const OptionRow> rows_;
    bool cd_hardware_ = false;
    cores::minimig::DriveSounds sounds_ = cores::minimig::DriveSounds::Absent;
    FixedStr<kOptionTextChars + 1, StrFit::Clip> text_{};
};

}
