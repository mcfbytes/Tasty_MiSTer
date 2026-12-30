// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

#include "cores/load_notice.h"
#include "cores/x86/cmos_register.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "os/clock.h"
#include "proto/disk_act.h"
#include "svc/card_writer.h"
#include "svc/vfs.h"

namespace mister::cores::x86 {

class CmosStore {
    TASTY_SEAT_RESIDENT(Io);

public:
    using Instant = proto::DiskAct::NotBefore;

    static constexpr std::chrono::seconds kPeriod{1};

    static constexpr std::chrono::milliseconds kReadAgain{100};
    static constexpr infra::Tally kLastReads{3};

    static constexpr std::chrono::seconds kRetry{10};

    CmosStore(const svc::Vfs& vfs, const os::IClock& clock, std::string path);

    void started() noexcept;

    void closing() noexcept;

    void forget() noexcept;

    [[nodiscard]] proto::DiskAct start() noexcept;
    void take(std::span<const std::byte, proto::kDiskActBytes> bytes) noexcept;

    [[nodiscard]] std::optional<Instant> next_turn() const noexcept;

    [[nodiscard]] bool owes() const noexcept { return phase_ == Phase::Closing; }

    [[nodiscard]] ServantNotice take_notice() noexcept;

    [[nodiscard]] infra::Tally stores() const noexcept { return stores_; }

    [[nodiscard]] infra::Tally failures() const noexcept { return failures_; }

private:
    enum class Phase : std::uint8_t { Shut, Open, Closing };

    enum class Out : std::uint8_t { None, Turn, Last };

    [[nodiscard]] bool judge_(const X86CmosImage& read) noexcept;
    void store_(const X86CmosImage& image) noexcept;

    [[nodiscard]] bool replace_(const X86CmosImage& image) noexcept;

    [[nodiscard]] bool keep_former_() noexcept;

    const svc::Vfs& vfs_;
    const os::IClock& clock_;
    svc::CardWriter writer_;
    const std::string path_;

    Phase phase_ = Phase::Shut;
    Out out_ = Out::None;
    Instant due_{};
    std::optional<X86CmosImage> saved_{};
    std::optional<X86CmosImage> unsettled_{};
    infra::Tally last_reads_{};
    bool former_kept_ = false;
    bool told_ = false;
    ServantNotice notice_ = ServantNotice::None;
    infra::Tally stores_{};
    infra::Tally failures_{};
};

}
