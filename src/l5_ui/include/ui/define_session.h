// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <chrono>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

#include "app/hd/canvas_model.h"
#include "app/input/capture_frame.h"
#include "app/input/capture_hit.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "os/raw_monotonic_clock.h"
#include "svc/config/menu_confirm.h"
#include "svc/types.h"
#include "ui/joymap_blob.h"
#include "ui/joymap_page.h"
#include "ui/types.h"

namespace mister::ui {

class DefineSession {
    TASTY_SEAT_RESIDENT(Ui);

public:
    enum class Pass : std::uint8_t { System, Core, Alt };
    enum class Phase : std::uint8_t {
        Pick,
        Prompt,
        Lost,
        Swap,
        AskAlt,
        Done,
        Cancelled,
    };

    enum class Act : std::uint8_t { None, Redescribe, Rearm, Store, Save, Leave };
    using Clock = os::RawMonotonicClock;

    struct PromptCount {
        std::size_t v = 0;
        using affine_count = PromptCount;
        friend constexpr auto operator<=>(PromptCount, PromptCount) = default;
    };

    struct PromptAt {
        std::size_t v = 0;
        using affine_count = PromptCount;
        using affine_index = PromptAt;

        [[nodiscard]] constexpr app::hd::StepNumber step() const noexcept {
            return app::hd::StepNumber::clamped(v + 1);
        }

        friend constexpr auto operator<=>(PromptAt, PromptAt) = default;
    };

    static constexpr std::chrono::seconds kIdle{30};

    static constexpr std::chrono::milliseconds kCancelHold{1000};

    DefineSession(
        Pass pass,
        std::vector<JoyMapPrompt> prompts,
        std::optional<svc::KeyHash> only,
        JoyMapBlob start,
        Clock::time_point now
    );

    Act on_hit(const app::input::CaptureHit& hit, Clock::time_point now);

    void rebase(const JoyMapBlob& base) noexcept;

    void menu_from(const JoyMapBlob& system_map) noexcept;

    Act on_frame(const app::input::CaptureFrame& frame, Clock::time_point now);

    Act on_back(Clock::time_point now);

    Act skip(Clock::time_point now);
    Act undefine(Clock::time_point now);
    Act clear_all(Clock::time_point now);
    Act reset_to_default(Clock::time_point now);

    Act finish(Clock::time_point now);
    Act cancel();

    Act answer_swap(svc::MenuConfirm confirm);

    Act answer_alt(bool yes, Clock::time_point now);
    Act tick(Clock::time_point now);

    [[nodiscard]] Phase phase() const noexcept { return phase_; }

    [[nodiscard]] Pass pass() const noexcept { return pass_; }

    [[nodiscard]] PromptAt current() const noexcept { return cur_; }

    [[nodiscard]] std::size_t count() const noexcept { return prompts_.size(); }

    [[nodiscard]] const JoyMapBlob& blob() const noexcept { return blob_; }

    [[nodiscard]] const std::optional<app::input::CaptureHit>& lock() const noexcept {
        return lock_;
    }

    [[nodiscard]] std::optional<svc::MenuConfirm> swap_answer() const noexcept { return swap_; }

    [[nodiscard]] app::hd::CanvasModel canvas() const;

private:
    enum class MenuVerb : std::uint8_t { None, Held, Skip, Cancel };

    [[nodiscard]] MenuVerb menu_verb_(
        const app::input::CaptureFrame& f,
        bool made,
        Clock::time_point now
    );

    [[nodiscard]] std::array<svc::EvdevCode, 2> menu_keys_() const noexcept;
    [[nodiscard]] bool is_menu_key_(svc::EvdevCode code) const noexcept;
    Act capture_(svc::EvdevCode code, Clock::time_point now);
    Act capture_axis_(const app::input::CaptureFrame& f, Clock::time_point now);
    Act capture_menu_(const app::input::CaptureFrame& f, bool made, Clock::time_point now);
    Act answer_face_(svc::EvdevCode code);
    [[nodiscard]] bool axis_taken_(svc::EvdevCode axis) const noexcept;

    void store_button_(BlobWord word, svc::EvdevCode code) noexcept;
    void clear_button_(BlobWord word) noexcept;
    void clear_prompt_(const JoyMapPrompt& p) noexcept;
    Act advance_(Clock::time_point now);
    Act end_();
    void restart_(Clock::time_point now) noexcept;
    void forget_presses_() noexcept;
    [[nodiscard]] app::hd::PadPart part_of_(svc::EvdevCode code) const noexcept;

    [[nodiscard]] PromptAt end_at_() const noexcept;

    [[nodiscard]] bool asking_() const noexcept { return cur_ < end_at_(); }

    [[nodiscard]] const JoyMapPrompt& asked_() const noexcept;

    Pass pass_;
    std::vector<JoyMapPrompt> prompts_;
    std::optional<svc::KeyHash> only_;
    JoyMapBlob start_;
    JoyMapBlob blob_;
    Phase phase_ = Phase::Pick;
    Phase resume_ = Phase::Prompt;
    PromptAt cur_{};
    std::optional<app::input::CaptureHit> lock_{};
    std::optional<app::input::CaptureFrame> last_{};
    std::optional<Clock::time_point> menu_down_{};

    std::optional<svc::EvdevCode> pending_{};

    std::array<svc::EvdevCode, 2> chord_{};

    std::array<svc::EvdevCode, 2> system_menu_{};

    bool need_centre_ = false;
    Clock::time_point last_step_;
    std::optional<svc::MenuConfirm> swap_{};
};

[[nodiscard]] std::vector<JoyMapPrompt> define_prompts(
    DefineSession::Pass pass,
    std::string_view j_names
);

}
