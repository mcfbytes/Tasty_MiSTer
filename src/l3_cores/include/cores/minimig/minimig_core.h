// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "cores/config_blob.h"
#include "cores/config_slots.h"
#include "cores/core.h"
#include "cores/disk_port.h"
#include "cores/drive_act.h"
#include "cores/mount_state.h"
#include "cores/sector_kick.h"
#include "cores/slot_mount.h"
#include "cores/minimig/drive_count.h"
#include "cores/minimig/io_frame_sink.h"
#include "cores/minimig/minimig_cd_units.h"
#include "cores/minimig/minimig_config.h"
#include "cores/minimig/minimig_hard_disks.h"
#include "cores/minimig/minimig_options.h"
#include "cores/option_rows.h"
#include "infra/error.h"
#include "infra/fixed_str.h"
#include "infra/indexed_array.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "proto/disk_protocol_row.h"
#include "proto/drive_speed.h"
#include "proto/image_sink.h"
#include "proto/link/wire.h"
#include "proto/types.h"

namespace mister::cores::minimig {

class MinimigCore final : public Core,
                          public IConfigSlots,
                          public IOptionRows,
                          public ISectorKick,
                          public ISlotMount {
    TASTY_SEAT_RESIDENT(RT);

public:
    static constexpr proto::IoIndex kKickstartSlot{4};
    static constexpr proto::IoIndex kExtRomSlot{5};

    static constexpr std::uint8_t kFloppyDrives = 4;

    static constexpr std::size_t kFloppyPathBytes = 1024;

    MinimigCore(const CoreProfile& profile, const HostServices& host)
        : Core(profile, host),
          options_(profile.option_rows) {}

    [[nodiscard]] Ex<void> apply(proto::link::Wire& wire, ConfigBlob value) override;
    [[nodiscard]] std::span<const std::byte> value(
        std::span<std::byte> dst
    ) const noexcept override;

    [[nodiscard]] std::span<const OptionRow> option_rows() const noexcept override {
        TASTY_SEAT_BODY(MinimigCore);
        return profile().option_rows;
    }

    [[nodiscard]] OptionRowView option_view(proto::OptionRowIndex row) noexcept override;
    [[nodiscard]] Ex<void> set_option(
        proto::link::Wire& wire,
        proto::OptionRowIndex row,
        proto::FieldValue choice
    ) override;

    [[nodiscard]] const IoFrameSink::Tally& frame_tally() const noexcept { return frames_.tally(); }

    void service_kick(proto::link::Wire& wire) noexcept override;

    [[nodiscard]] MountState mount_slot(
        proto::link::Wire& wire,
        proto::SlotIndex slot,
        std::string_view path
    ) override;

    [[nodiscard]] bool cd_hardware() const noexcept { return options_.cd_hardware(); }

private:
    struct FloppyBind {
        FixedStr<kFloppyPathBytes, StrFit::Clip> path{};
        bool out = false;
        bool bound = false;
        bool read_only = false;
    };

    [[nodiscard]] Ex<void> do_adopt(proto::link::Wire& wire, const CoreAdopt& a) override;

    [[nodiscard]] Ex<void> on_mount(
        proto::link::Wire& wire,
        proto::IoIndex slot,
        const MountedPath& image
    ) override;

    [[nodiscard]] infra::OptRef<IConfigSlots> on_config_slots() noexcept override {
        return infra::OptRef<IConfigSlots>{*this};
    }

    [[nodiscard]] infra::OptRef<IOptionRows> on_options() noexcept override {
        return infra::OptRef<IOptionRows>{*this};
    }

    [[nodiscard]] proto::IImageSink& on_image_sink() noexcept override { return frames_; }

    [[nodiscard]] Ex<RowsMoved> on_osd_opened(proto::link::Wire& wire) override;

    [[nodiscard]] infra::OptRef<ISectorKick> on_sector_kick() noexcept override {
        return infra::OptRef<ISectorKick>{*this};
    }

    [[nodiscard]] infra::OptRef<ISlotMount> on_slot_mount() noexcept override {
        return infra::OptRef<ISlotMount>{*this};
    }

    [[nodiscard]] Ex<RowsMoved> on_apply_load_facts(
        proto::link::Wire& wire,
        std::span<const std::uint8_t> facts,
        const FactFiles& files
    ) override;

    [[nodiscard]] infra::OptRef<IDiskPort> floppy_port_() noexcept;
    [[nodiscard]] infra::OptRef<IDiskPort> ide_port_() noexcept;
    [[nodiscard]] infra::OptRef<IDiskPort> cd_port_() noexcept;

    [[nodiscard]] static std::optional<proto::DiskUnit> floppy_of_(proto::SlotIndex slot) noexcept;
    void detach_floppies_() noexcept;
    void eject_floppy_(proto::DiskUnit unit) noexcept;

    [[nodiscard]] std::optional<proto::DiskUnit> floppy_row_(
        proto::OptionRowIndex row
    ) const noexcept;

    [[nodiscard]] DriveCount configured_drives_() const noexcept;

    [[nodiscard]] OptionRowView floppy_view_(proto::DiskUnit unit) noexcept;
    [[nodiscard]] Ex<void> count_floppies_(proto::link::Wire& wire, DriveAct act);

    [[nodiscard]] RowsMoved read_running_drives_(hal::ISpiTransport& port) noexcept;
    void bind_hard_disks_() noexcept;
    void bind_hard_disk_(const HardDisk& disk) noexcept;
    void bind_cd_drives_() noexcept;

    void order_cd_speed_() noexcept;
    void bind_cd_drive_(const CdDriveRow& drive) noexcept;

    void apply_start_preset_(MinimigConfig::Preset preset, proto::FileSize kickstart) noexcept;

    [[nodiscard]] bool probe_cd_hardware_(hal::ISpiTransport& port) const noexcept;

    MinimigConfig cfg_ = MinimigConfig::defaults();
    IoFrameSink frames_;
    MinimigOptions options_;
    infra::IndexedArray<FloppyBind, kFloppyDrives, proto::DiskUnit> floppies_{};
    proto::DiskUnits trays_{};

    bool ide_music_ = false;
    DriveCount running_{1};
    ZeroDrives takes_none_ = ZeroDrives::Unsupported;
    FixedStr<kOptionTextChars + 1, StrFit::Clip> floppy_text_{};
};

}
