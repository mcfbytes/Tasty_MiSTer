// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "app/crt_console.h"
#include "app/hps_framebuffer.h"
#include "app/terminal_recipe.h"
#include "app/terminal_script.h"
#include "app/video_pump_stats.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/coworker.h"
#include "os/child_process.h"
#include "os/clock.h"
#include "os/deadline.h"
#include "os/vt_console.h"

namespace mister::app {

enum class TerminalPhase : std::uint8_t { Idle, Starting, Running, Ended, Failed, Detached };

class FbTerminalHost final : public xthread::ICoworker {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Wiring {
        HpsFramebuffer& fb;
        os::IVtSwitch& vt;
        os::IVtMode& vt_mode;
        const VideoStatsCell& video_stats;
        const os::IClock& clock;
        TerminalRecipe recipe;
    };

    explicit FbTerminalHost(Wiring w) noexcept;

    [[nodiscard]] Ex<void> launch(const TerminalScript& script) noexcept;

    [[nodiscard]] bool left_running() noexcept;

    void resume() noexcept;

    [[nodiscard]] bool view_missed() noexcept { return left_running() && missed_; }

    void serve() noexcept override;
    void on_pause() noexcept override;
    void on_stop() noexcept override;

    void finish() noexcept;

    void leave() noexcept;

    void detach() noexcept;

    [[nodiscard]] TerminalPhase phase() const noexcept { return phase_; }

    [[nodiscard]] bool exited_clean() const noexcept { return exited_clean_; }

    [[nodiscard]] bool child_running() const noexcept {
        return child_.has_value() && !child_->reaped();
    }

    [[nodiscard]] std::string_view last_path() const noexcept { return last_path_; }

    [[nodiscard]] const TerminalRecipe& recipe() const noexcept { return w_.recipe; }

    [[nodiscard]] std::optional<CrtConsole> crt_console() const noexcept {
        return w_.fb.crt_console();
    }

    static constexpr std::chrono::seconds kResumeSettle{5};

private:
    void spawn_() noexcept;
    void reap_() noexcept;
    void drop_lease_() noexcept;
    void retry_drop_() noexcept;
    void reraise_() noexcept;
    void settle_() noexcept;
    [[nodiscard]] bool vt_in_text_() noexcept;
    [[nodiscard]] bool vt_landed_() noexcept;
    [[nodiscard]] bool write_script_(const TerminalScript& script) noexcept;

    Wiring w_;
    std::optional<os::ChildProcess> child_{};
    std::optional<FbLease> lease_{};
    TerminalPhase phase_ = TerminalPhase::Idle;
    os::Deadline settle_by_ = os::Deadline::immediate();
    infra::Tally applies_seen_{};
    bool drop_owed_ = false;

    bool raise_owed_ = false;

    bool spawn_owed_ = false;
    bool missed_ = false;
    std::string last_path_{};
    bool exited_clean_ = false;
};

}
