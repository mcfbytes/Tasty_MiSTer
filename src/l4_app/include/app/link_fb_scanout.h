// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>

#include "hal/fb_scanout.h"
#include "hal/fpga_aperture.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "svc/video/video_service.h"

namespace mister::app {

class LinkFbScanout final : public hal::IFbScanout {
    TASTY_SEAT_RESIDENT(Ui);

public:
    LinkFbScanout(
        svc::video::VideoService::IVideoWireSink& wire,
        const hal::FpgaAperture& aperture
    ) noexcept
        : wire_(wire),
          aperture_(aperture) {}

    LinkFbScanout(const LinkFbScanout&) = delete;
    LinkFbScanout& operator=(const LinkFbScanout&) = delete;

    [[nodiscard]] Ex<void> show(const hal::FbPicture& picture) override;

    [[nodiscard]] Ex<void> show_core() override;

    [[nodiscard]] const hal::FbScanoutCaps& caps() const noexcept override {
        TASTY_SEAT_BODY(LinkFbScanout);
        return kCaps;
    }

private:
    static constexpr std::array<hal::FbLayout, 8> kLayouts{
        hal::FbLayout{hal::FbFormat::Argb8888, hal::ChannelOrder::Rgb},
        hal::FbLayout{hal::FbFormat::Argb8888, hal::ChannelOrder::Bgr},
        hal::FbLayout{hal::FbFormat::Argb1555, hal::ChannelOrder::Rgb},
        hal::FbLayout{hal::FbFormat::Argb1555, hal::ChannelOrder::Bgr},
        hal::FbLayout{hal::FbFormat::Rgb565, hal::ChannelOrder::Rgb},
        hal::FbLayout{hal::FbFormat::Rgb565, hal::ChannelOrder::Bgr},
        hal::FbLayout{hal::FbFormat::Pal8, hal::ChannelOrder::Rgb},
        hal::FbLayout{hal::FbFormat::Pal8, hal::ChannelOrder::Bgr},
    };

    static constexpr hal::FbScanoutCaps kCaps = hal::FbScanoutCaps::reading(kLayouts);

    svc::video::VideoService::IVideoWireSink& wire_;
    hal::FpgaAperture aperture_;
};

}
