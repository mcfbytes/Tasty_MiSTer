// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>

#include "infra/park_timeout.h"
#include "infra/xthread/coworker.h"
#include "infra/prelude.h"

namespace mister::svc {

enum class LaneClass : std::uint8_t { Deadline, Bulk };

class IIoCoworker : public xthread::ICoworker {
public:
    [[nodiscard]] virtual bool idle() const noexcept = 0;

    [[nodiscard]] virtual bool quiescent() const noexcept { return idle(); }

    [[nodiscard]] virtual infra::ParkTimeout poll_period() const noexcept {
        return infra::kForever;
    }

protected:
    IIoCoworker() = default;
};

class IIoBody {
public:
    virtual ~IIoBody() = default;
    IIoBody(const IIoBody&) = delete;
    IIoBody& operator=(const IIoBody&) = delete;
    IIoBody(IIoBody&&) = delete;
    IIoBody& operator=(IIoBody&&) = delete;

    virtual void serve(LaneClass cls) noexcept = 0;

    [[nodiscard]] virtual bool deadline_idle() const noexcept = 0;
    [[nodiscard]] virtual bool idle() const noexcept = 0;
    [[nodiscard]] virtual bool quiescent() const noexcept = 0;

    [[nodiscard]] virtual bool may_stop() const noexcept = 0;

    [[nodiscard]] virtual infra::ParkTimeout poll_period() const noexcept = 0;
    virtual void on_pause() noexcept = 0;
    virtual void on_resume() noexcept = 0;
    virtual void on_stop() noexcept = 0;

protected:
    IIoBody() = default;
};

}
