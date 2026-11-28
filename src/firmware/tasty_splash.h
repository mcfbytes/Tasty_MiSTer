// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <chrono>
#include <cstdint>
#include <optional>

#include "hal/fpga_aperture.h"
#include "hal/fpga_memory.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/video/video_service.h"

namespace mister::app {
struct OutputSize;
}

namespace mister::fw {

class TastySplash {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr std::uint32_t kDefaultW = 1280;
    static constexpr std::uint32_t kDefaultH = 720;
    static constexpr hal::LinkWord kFbEnWord{0x8016};
    static constexpr std::chrono::nanoseconds kShowNs{std::chrono::seconds{2}};

    [[nodiscard]] Ex<void> map(
        const hal::ApertureRegion& fb,
        const hal::FpgaAperture& aperture
    ) noexcept;

    [[nodiscard]] Ex<void> adopt(
        const hal::ApertureRegion& fb,
        hal::FpgaMemory mem,
        const hal::FpgaAperture& aperture
    ) noexcept;
    [[nodiscard]] bool blit(app::OutputSize out) noexcept;
    [[nodiscard]] Ex<void> show(
        svc::video::VideoService::IVideoWireSink& wire,
        app::OutputSize out
    ) noexcept;
    [[nodiscard]] Ex<void> hide(svc::video::VideoService::IVideoWireSink& wire) noexcept;

    [[nodiscard]] bool mapped() const noexcept { return fb_.has_value(); }

    [[nodiscard]] static std::uint32_t pixel(std::uint32_t x, std::uint32_t y) noexcept;

private:
    [[nodiscard]] static Ex<hal::FabricAddr> wire_address_(
        const hal::ApertureRegion& fb,
        const hal::FpgaAperture& aperture
    ) noexcept;

    std::optional<hal::FpgaMemory> fb_{};
    std::optional<hal::ApertureRegion> fb_region_{};
    std::optional<hal::FabricAddr> fb_wire_{};
};

}
