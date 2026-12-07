// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "app/reboot_ctx.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "proto/link_op.h"

namespace mister::svc {
class IStorageLifecycle;
}

namespace mister::app {

class FencedCoreSignals;
class NvramUpload;
class WindowJobService;

class RebootAnswer {
    TASTY_SEAT_RESIDENT(RT);

public:
    class Host {
    public:
        [[nodiscard]] virtual bool reboot_push_quiesced(proto::RebootSeq seq) noexcept = 0;

    protected:
        Host() = default;
        Host(const Host&) = default;
        Host& operator=(const Host&) = default;
        ~Host() = default;
    };

    struct Wiring {
        infra::OptRef<WindowJobService> window_jobs;
        infra::OptRef<svc::IStorageLifecycle> storage_life;
    };

    enum class After : std::uint8_t { EndStartAndFail, CountStale, ReleaseBus };

    explicit RebootAnswer(const Wiring& w) noexcept
        : window_jobs_(w.window_jobs),
          storage_life_(w.storage_life) {}

    [[nodiscard]] After on_reboot_now(const proto::LinkOp::RebootNow& a, const RebootCtx& cx);

    void answer_reboot(Host& host, const RebootCtx& cx) noexcept;

    [[nodiscard]] bool rebooting() const noexcept { return quiesce_.phase != RebootPhase::Idle; }

private:
    enum class RebootPhase : std::uint8_t { Idle, Quiescing, ResetHeld, Answered };

    struct RebootState {
        RebootPhase phase = RebootPhase::Idle;
        proto::RebootSeq seq{};
    };

    [[nodiscard]] After perform_reboot_() const noexcept;
    [[nodiscard]] bool io_settled_(const RebootCtx& cx) const noexcept;
    void hold_reset_once_saved_(const RebootCtx& cx);

    infra::OptRef<WindowJobService> window_jobs_{};
    infra::OptRef<svc::IStorageLifecycle> storage_life_{};
    RebootState quiesce_{};
};

}
