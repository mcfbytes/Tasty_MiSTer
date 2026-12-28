// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <optional>

#include "infra/decimal_text.h"
#include "infra/prelude.h"
#include "os/signal_number.h"

namespace mister::os {

class ChildProcessExit {
public:
    using SignalNumber = os::SignalNumber;

    struct ExitStatus {
        int v = 0;

        [[nodiscard]] constexpr bool is_success() const noexcept { return v == 0; }

        [[nodiscard]] infra::DecimalText text() const noexcept { return infra::DecimalText{v}; }

        friend constexpr bool operator==(ExitStatus, ExitStatus) = default;
    };

    struct WaitStatus {
        int v = 0;
        [[nodiscard]] bool signalled() const noexcept;
        [[nodiscard]] ExitStatus exit_status() const noexcept;
        [[nodiscard]] SignalNumber signal() const noexcept;
    };

    [[nodiscard]] static ChildProcessExit from_wait_status(WaitStatus status) noexcept;

    [[nodiscard]] static constexpr ChildProcessExit exited(ExitStatus status) noexcept {
        return ChildProcessExit{Kind::Exited, status, SignalNumber{}};
    }

    [[nodiscard]] static constexpr ChildProcessExit killed_by(SignalNumber signal) noexcept {
        return ChildProcessExit{Kind::Signalled, ExitStatus{}, signal};
    }

    [[nodiscard]] static constexpr ChildProcessExit failed() noexcept {
        return ChildProcessExit{Kind::ReapFailed, ExitStatus{}, SignalNumber{}};
    }

    [[nodiscard]] constexpr bool succeeded() const noexcept {
        return kind_ == Kind::Exited && status_.is_success();
    }

    [[nodiscard]] constexpr bool signalled() const noexcept { return kind_ == Kind::Signalled; }

    [[nodiscard]] constexpr bool reap_failed() const noexcept { return kind_ == Kind::ReapFailed; }

    [[nodiscard]] constexpr bool exited_with(ExitStatus status) const noexcept {
        return kind_ == Kind::Exited && status_ == status;
    }

    [[nodiscard]] constexpr std::optional<ExitStatus> exit_status() const noexcept {
        if (kind_ != Kind::Exited)
            return std::nullopt;
        return status_;
    }

    [[nodiscard]] constexpr std::optional<SignalNumber> signal() const noexcept {
        if (kind_ != Kind::Signalled)
            return std::nullopt;
        return signal_;
    }

private:
    enum class Kind : std::uint8_t { Exited, Signalled, ReapFailed };

    constexpr ChildProcessExit(Kind kind, ExitStatus status, SignalNumber signal) noexcept
        : kind_(kind),
          status_(status),
          signal_(signal) {}

    Kind kind_ = Kind::Exited;
    ExitStatus status_{};
    SignalNumber signal_{};
};

}
