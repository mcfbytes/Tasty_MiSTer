// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <span>
#include <string_view>

#include "cores/disk_servant.h"
#include "cores/drive_tally.h"
#include "cores/minimig/cd_disc.h"
#include "cores/minimig/cd_drives.h"
#include "cores/minimig/cd_slot.h"
#include "infra/seat.h"
#include "os/clock.h"
#include "proto/disk_act.h"
#include "proto/disk_notice.h"
#include "proto/drive_speed.h"
#include "proto/types.h"
#include "svc/vfs.h"

namespace mister::cores::minimig {

class CdServant final : public IDiskServant {
    TASTY_SEAT_RESIDENT(Io);

public:
    static constexpr proto::DiskUnit kCd32Unit{0};
    static constexpr proto::DiskUnit kCdtvUnit{1};

    explicit CdServant(const svc::Vfs& vfs) : vfs_(vfs), drives_(vfs) {}

    CdServant(const svc::Vfs& vfs, const os::IClock& clock) : vfs_(vfs), drives_(vfs, clock) {}

    [[nodiscard]] MountState bind(proto::DiskUnit unit, std::string_view path) noexcept override;

    [[nodiscard]] proto::DiskAct start(
        const proto::user_io::PollFrame&,
        std::span<std::byte, proto::kDiskActBytes>
    ) noexcept override {
        TASTY_SEAT_BODY(CdServant);
        return proto::DiskAct::none();
    }

    [[nodiscard]] proto::DiskAct resume(
        std::span<std::byte, proto::kDiskActBytes>
    ) noexcept override {
        TASTY_SEAT_BODY(CdServant);
        return proto::DiskAct::none();
    }

    [[nodiscard]] proto::DiskAct start_wide(
        const proto::user_io::PollFrame& block,
        std::span<std::byte, proto::kDiskSlotBytes> bytes
    ) noexcept override;
    [[nodiscard]] proto::DiskAct resume_wide(
        std::span<std::byte, proto::kDiskSlotBytes> bytes
    ) noexcept override;

    void notice(proto::DiskNotice which) noexcept override;

    [[nodiscard]] bool owes_leaving() const noexcept override {
        TASTY_SEAT_BODY(CdServant);
        return drives_.owes_leaving();
    }

    void set_speed(proto::DriveSpeed speed) noexcept override;
    void release() noexcept override;

    [[nodiscard]] std::optional<DriveTally> tally() const noexcept override {
        TASTY_SEAT_BODY(CdServant);
        return drives_.tally();
    }

    [[nodiscard]] const CdDrives& drives() const noexcept { return drives_; }

private:
    [[nodiscard]] static std::optional<CdSlot> slot_of_(proto::DiskUnit unit) noexcept;

    [[nodiscard]] std::optional<CdDisc> mount_(std::string_view path) const noexcept;

    const svc::Vfs& vfs_;
    CdDrives drives_;
};

}
