// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "app/event_sink.h"
#include "app/screenshot_queue.h"
#include "app/shot_name.h"
#include "app/shot_outcome.h"
#include "app/shot_ticket.h"
#include "cores/core_folders.h"
#include "infra/xthread/coworker.h"
#include "infra/fixed_ring.h"
#include "infra/opt_ref.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/telemetry.h"
#include "svc/config_snapshot.h"

namespace mister::app {

class IdentityLatch;

class ScreenshotPump : public xthread::ICoworker {
    TASTY_SEAT_RESIDENT(Ui);

public:
    using ConfigSource = xthread::Telemetry<svc::ConfigSnapshot, SeatTag::Main>;

    struct Wiring {
        ScreenshotQueue& queue;
        infra::OptRef<IEventSink> sink{};
        infra::OptRef<const ConfigSource> config{};
        infra::OptRef<const IdentityLatch> identity{};
    };

    explicit ScreenshotPump(Wiring w) noexcept
        : shots_(w.queue),
          sink_(w.sink),
          config_(w.config),
          identity_(w.identity) {}

    [[nodiscard]] bool take(std::string_view path, bool scaled) noexcept;

    [[nodiscard]] std::optional<ShotTicket> take_ticketed(
        const ShotName& name,
        bool scaled
    ) noexcept;

    [[nodiscard]] ShotOutcome outcome(ShotTicket ticket) const noexcept;

    void set_format(ScreenshotQueue::Format f) noexcept {
        TASTY_SEAT_BODY(ScreenshotPump);
        format_ = f;
    }

    [[nodiscard]] ScreenshotQueue::Format format() const noexcept {
        TASTY_SEAT_BODY(ScreenshotPump);
        return format_;
    }

    void serve() noexcept override;

    void on_stop() noexcept override;

    infra::Tally armed() const noexcept {
        TASTY_SEAT_BODY(ScreenshotPump);
        return armed_;
    }

    infra::Tally reaped() const noexcept {
        TASTY_SEAT_BODY(ScreenshotPump);
        return reaped_;
    }

private:
    [[nodiscard]] bool submit_(std::string_view path, bool scaled, ShotTicket ticket) noexcept;

    void follow_format_() noexcept;

    [[nodiscard]] cores::FolderName folder_() const noexcept;

    ScreenshotQueue& shots_;
    infra::OptRef<IEventSink> sink_;
    infra::OptRef<const ConfigSource> config_;
    infra::OptRef<const IdentityLatch> identity_;
    ConfigSource::Reader config_reader_{};
    svc::ConfigSnapshot config_body_{};
    ScreenshotQueue::Format format_ = ScreenshotQueue::Format::Png;

    struct Ended {
        ShotTicket ticket{};
        ShotOutcome outcome{};
    };

    ShotTicket newest_{};

    infra::FixedRing<Ended, 2 * ScreenshotQueue::kDepth> ended_{};
    infra::Tally armed_{};
    infra::Tally reaped_{};
};

}
