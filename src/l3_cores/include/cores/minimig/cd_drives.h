// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string_view>

#include "cores/minimig/akiko_drive.h"
#include "cores/minimig/cd_bus.h"
#include "cores/minimig/cd_disc.h"
#include "cores/minimig/cd_slot.h"
#include "cores/minimig/cd_status.h"
#include "cores/minimig/cr511_drive.h"
#include "infra/seat.h"
#include "os/clock.h"
#include "os/monotonic_clock.h"
#include "proto/disk_act.h"
#include "proto/drive_speed.h"
#include "proto/user_io/poll_frame.h"
#include "svc/vfs.h"

namespace mister::cores::minimig {

class CdDrives {
    TASTY_SEAT_RESIDENT(Io);

public:
    using Instant = proto::DiskAct::NotBefore;
    using BulkBytes = cd_bus::BulkBytes;

    static constexpr std::chrono::milliseconds kTickCap{5};

    static constexpr std::chrono::milliseconds kTickFloor{1};

    explicit CdDrives(const svc::Vfs& vfs) : clock_(own_clock_), akiko_(vfs) {}

    CdDrives(const svc::Vfs& vfs, const os::IClock& clock) : clock_(clock), akiko_(vfs) {}

    void set_active(CdSlot slot, bool on) noexcept;

    void bind(CdSlot slot, std::optional<CdDisc> disc, std::string_view path) noexcept;

    void set_speed(proto::DriveSpeed speed) noexcept;

    void reset() noexcept;

    void osd_opened() noexcept;

    void begin_core() noexcept;

    [[nodiscard]] proto::DiskAct serve(
        const proto::user_io::PollFrame& block,
        BulkBytes bulk
    ) noexcept;

    [[nodiscard]] proto::DiskAct settle(BulkBytes bulk) noexcept;

    [[nodiscard]] const AkikoDrive& akiko() const noexcept { return akiko_; }

    [[nodiscard]] const Cr511Drive& cdtv() const noexcept { return cdtv_; }

private:
    enum class Out : std::uint8_t { None, Akiko, Cdtv, Tick };

    void route_(const proto::user_io::PollFrame& block) noexcept;

    void lost_() noexcept;

    [[nodiscard]] proto::DiskAct sent_(Out from, proto::DiskAct act) noexcept;

    [[nodiscard]] proto::DiskAct ask_drives_(BulkBytes bulk) noexcept;

    [[nodiscard]] proto::DiskAct tick_(Instant now) noexcept;

    os::MonotonicClock own_clock_{};
    const os::IClock& clock_;
    AkikoDrive akiko_;
    Cr511Drive cdtv_;
    Out out_ = Out::None;
    Out last_ = Out::Cdtv;

    bool status_fresh_ = false;
};

}
