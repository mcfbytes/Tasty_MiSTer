// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <ctime>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "app/capture/bmp_encoder.h"
#include "app/capture/frame_source.h"
#include "app/capture/png_encoder.h"
#include "app/screenshot_queue.h"
#include "app/shot_outcome.h"
#include "infra/opt_ref.h"
#include "infra/seat.h"
#include "infra/tally.h"

namespace mister::fw {

[[nodiscard]] std::string shot_file_name(
    const std::tm& at,
    std::string_view word,
    app::ScreenshotQueue::Format format,
    unsigned nth
);

class ScreenshotDrain {
    TASTY_SEAT_RESIDENT(Diag);

public:
    ScreenshotDrain(
        app::ScreenshotQueue& queue,
        infra::OptRef<app::capture::IFrameSource> source
    ) noexcept
        : queue_(queue),
          source_(source) {}

    ScreenshotDrain(const ScreenshotDrain&) = delete;
    ScreenshotDrain& operator=(const ScreenshotDrain&) = delete;

    void set_dir(std::string dir) noexcept { dir_ = std::move(dir); }

    void drain() noexcept;

    [[nodiscard]] infra::Tally written() const noexcept { return written_; }

    [[nodiscard]] infra::Tally failed() const noexcept { return failed_; }

    [[nodiscard]] std::uint32_t drops() const noexcept { return queue_.drops(); }

    [[nodiscard]] std::uint32_t result_drops() const noexcept { return queue_.result_drops(); }

    [[nodiscard]] app::capture::IFrameSource::Counts source_counts() const noexcept {
        return source_ ? source_->counts() : app::capture::IFrameSource::Counts{};
    }

private:
    [[nodiscard]] app::ShotVerdict serve(app::ScreenshotQueue::Shot& shot) noexcept;
    [[nodiscard]] app::ShotVerdict write_file(
        app::ScreenshotQueue::Shot& shot,
        const std::vector<std::uint8_t>& bytes
    ) const noexcept;

    app::ScreenshotQueue& queue_;
    app::capture::PngEncoder png_;
    app::capture::BmpEncoder bmp_;
    infra::OptRef<app::capture::IFrameSource> source_;
    std::string dir_;
    infra::Tally written_{};
    infra::Tally failed_{};
};

}
