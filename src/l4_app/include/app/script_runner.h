// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

#include "app/script_output.h"
#include "app/types.h"
#include "app/ui_request.h"
#include "infra/byte_count.h"
#include "infra/error.h"
#include "infra/park_timeout.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/unique_fd.h"
#include "os/child_process.h"

namespace mister::app {

class ScriptRunner {
    TASTY_SEAT_RESIDENT(Main);

public:
    static constexpr infra::ParkTimeout kPumpPeriod{20};

    static constexpr infra::ByteCount kPumpBytes{16 * 1024};

    ScriptRunner() = default;
    ScriptRunner(const ScriptRunner&) = delete;
    ScriptRunner& operator=(const ScriptRunner&) = delete;

    [[nodiscard]] Ex<void> start(std::string_view path, CorrelationTag run);

    void refuse(CorrelationTag run) noexcept;

    [[nodiscard]] Ex<void> stop(CorrelationTag run);

    [[nodiscard]] std::optional<Errc> on(
        const UiRequest::RunScript& req,
        const UiRequest::Head& head
    );
    [[nodiscard]] std::optional<Errc> on(
        const UiRequest::StopScript& req,
        const UiRequest::Head& head
    );

    void pump() noexcept;

    [[nodiscard]] bool running() const noexcept { return child_.has_value(); }

    [[nodiscard]] const ScriptOutputCell& cell() const noexcept { return cell_; }

private:
    void drain_(infra::ByteCount budget) noexcept;

    void take_(std::string_view bytes) noexcept;

    [[nodiscard]] bool keeps_(char c) noexcept;

    void end_line_() noexcept;

    void finish_(const os::ChildProcessExit& exit) noexcept;
    void fail_() noexcept;

    std::optional<os::ChildProcess> child_{};
    UniqueFd pipe_{};
    ScriptOutput out_{};

    ScriptOutput::Line partial_{};

    enum class Escape : std::uint8_t { None, Started, Csi };
    Escape escape_ = Escape::None;
    ScriptOutputCell cell_{};
};

}
