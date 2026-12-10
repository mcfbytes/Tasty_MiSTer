// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "app/video_ini_cell.h"
#include "infra/seat.h"
#include "os/deadline.h"
#include "svc/config/ini_edit.h"
#include "svc/config/safe_picture.h"
#include "svc/config/setting_value.h"

namespace mister::app {

class TrialOverlay final {
    TASTY_SEAT_RESIDENT(Main);

public:
    struct Entry {
        svc::SettingId id = svc::SettingId::kCount;
        svc::SettingValueText text{};
    };

    static constexpr std::chrono::seconds kBackstop{20};

    TrialOverlay() = default;
    TrialOverlay(const TrialOverlay&) = delete;
    TrialOverlay& operator=(const TrialOverlay&) = delete;

    [[nodiscard]] bool begin_trial(const svc::IniEdit& edit, os::Deadline backstop);

    void begin_rescue(svc::SafeAnalogStep analog, bool direct_video_off);

    void drop() noexcept;

    [[nodiscard]] VideoOverlay kind() const noexcept { return kind_; }

    [[nodiscard]] bool active() const noexcept { return kind_ != VideoOverlay::None; }

    [[nodiscard]] std::string text() const;

    [[nodiscard]] std::span<const svc::IniEdit> kept() const noexcept { return asked_; }

    [[nodiscard]] std::optional<os::Deadline> backstop() const noexcept { return backstop_; }

    [[nodiscard]] svc::SafeAnalogStep analog() const noexcept { return analog_; }

    [[nodiscard]] bool direct_video_off() const noexcept { return direct_video_off_; }

private:
    VideoOverlay kind_ = VideoOverlay::None;
    std::vector<Entry> entries_{};
    std::vector<svc::IniEdit> asked_{};
    std::optional<os::Deadline> backstop_{};
    svc::SafeAnalogStep analog_{};
    bool direct_video_off_ = false;
};

}
