// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <optional>
#include <string>
#include <utility>

#include "app/core_scope.h"
#include "app/mt32_link.h"
#include "app/mt32_sound.h"
#include "app/mt32_sysex.h"
#include "app/uart_view.h"
#include "infra/seat.h"
#include "infra/tally.h"
#include "infra/xthread/coworker.h"
#include "os/clock.h"

namespace mister::app {

class IBrowseSource;

namespace recents {
class UiWriteLane;
}

class Mt32UsbDesk final : public xthread::ICoworker {
    TASTY_SEAT_RESIDENT(Ui);

public:
    struct Wiring {
        const UartViewCell& uart;
        const IBrowseSource& storage;
        recents::UiWriteLane& writes;
        IMt32Link& link;
        const os::IClock& clock;
    };

    explicit Mt32UsbDesk(Wiring w) noexcept : w_(std::move(w)) {}

    void serve() noexcept override;

    [[nodiscard]] bool usb_midi() const noexcept;

    [[nodiscard]] bool enabled() const noexcept { return enabled_; }

    [[nodiscard]] Mt32Synth synth() const noexcept { return synth_; }

    [[nodiscard]] Mt32Rom rom() const noexcept { return rom_; }

    [[nodiscard]] Mt32SoundFont soundfont() const noexcept { return font_; }

    [[nodiscard]] bool reversed_stereo() const noexcept { return reversed_; }

    [[nodiscard]] bool retrying() const noexcept { return retry_.has_value(); }

    void toggle_enabled();

    void step_synth(Mt32Step dir);
    void step_rom(Mt32Step dir);
    void step_soundfont(Mt32Step dir);
    void toggle_stereo();
    void reboot();

    [[nodiscard]] bool save();

    [[nodiscard]] infra::Tally refusals() const noexcept { return refusals_; }

private:
    struct Retry {
        os::RawMonotonicClock::time_point deadline{};
        os::RawMonotonicClock::time_point next{};
    };

    void follow_();
    void load_();
    void retry_once_();

    [[nodiscard]] bool sends_() const noexcept { return enabled_ && usb_midi(); }

    [[nodiscard]] bool send_synth_(Mt32Synth synth);
    void send_(const Mt32SysEx& message);
    [[nodiscard]] std::string profile_rel_() const;

    Wiring w_;
    UartViewCell::Reader reader_{};
    UartView view_{};
    std::optional<CoreScope> scope_{};
    bool enabled_ = false;
    Mt32Synth synth_ = Mt32Synth::NotSet;
    Mt32Rom rom_ = Mt32Rom::Mt32Old;
    Mt32SoundFont font_{};
    bool reversed_ = false;
    std::optional<Retry> retry_{};
    infra::Tally refusals_{};
};

}
