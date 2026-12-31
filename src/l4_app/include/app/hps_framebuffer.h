// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "app/crt_console.h"
#include "app/fb_shrink.h"
#include "app/fb_tenancy.h"
#include "app/fb_view.h"
#include "app/hd_rect.h"
#include "app/output_geometry.h"
#include "app/picture_size.h"
#include "hal/fb_picture.h"
#include "hal/fb_scan_box.h"
#include "hal/fb_scanout.h"
#include "hal/phys_region.h"
#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/seat.h"
#include "infra/tally.h"

namespace mister::app {

struct FbScanWindow {
    HdRect box{};

    [[nodiscard]] static constexpr FbScanWindow whole(PictureSize out) noexcept {
        return FbScanWindow{HdRect{0, 0, out.width.v, out.rows.last_index() + 1}};
    }

    [[nodiscard]] static FbScanWindow centred(const FbView& picture, PictureSize out) noexcept;

    [[nodiscard]] hal::FbScanBox scan_box() const noexcept;
};

enum class FbReveal : std::uint8_t { AtOnce, Held };

class HpsFramebuffer {
    TASTY_SEAT_RESIDENT(Ui);

public:
    static constexpr std::string_view kModeParam = "/sys/module/MiSTer_fb/parameters/mode";

    HpsFramebuffer(
        hal::IFbScanout& scanout,
        const IOutputGeometry& output,
        hal::PhysRegion fb,
        std::string mode_param = std::string(kModeParam)
    ) noexcept
        : scanout_(scanout),
          output_(output),
          fb_(fb),
          mode_param_(std::move(mode_param)) {}

    HpsFramebuffer(const HpsFramebuffer&) = delete;
    HpsFramebuffer& operator=(const HpsFramebuffer&) = delete;

    void set_shrink(FbShrink shrink) noexcept { shrink_ = shrink; }

    void set_crt_console(std::optional<CrtConsole> console) noexcept { crt_console_ = console; }

    [[nodiscard]] std::optional<CrtConsole> crt_console() const noexcept { return crt_console_; }

    [[nodiscard]] Ex<FbLease> raise(FbTenant who) noexcept;

    [[nodiscard]] Ex<FbLease> raise_view(
        FbTenant who,
        const FbView& view,
        FbReveal when = FbReveal::AtOnce
    ) noexcept;

    [[nodiscard]] Ex<void> reveal(const FbLease& lease) noexcept;

    [[nodiscard]] Ex<void> drop(const FbLease& lease) noexcept;

    void rewrite_mode(const FbLease& lease) noexcept;

    [[nodiscard]] bool take_fb_cmd(std::string_view line) noexcept;

    void hold(bool on) noexcept { tenancy_.hold(on); }

    [[nodiscard]] bool raised() const noexcept { return tenancy_.claimed(); }

    [[nodiscard]] bool held() const noexcept { return tenancy_.held(); }

    [[nodiscard]] bool shows_console() const noexcept {
        return tenancy_.shown_full_by(FbTenant::Terminal);
    }

    [[nodiscard]] bool holds(const FbLease& lease) const noexcept { return tenancy_.holds(lease); }

    [[nodiscard]] const FbView& picture() const noexcept { return picture_; }

    [[nodiscard]] std::size_t region_bytes() const noexcept { return fb_.len; }

    [[nodiscard]] const hal::FbScanoutCaps& scanout_caps() const noexcept {
        return scanout_.caps();
    }

    [[nodiscard]] infra::Tally refused() const noexcept { return refused_; }

private:
    [[nodiscard]] Ex<void> publish_(const FbView& picture, const hal::FbScanBox& window) noexcept;

    void write_mode_param_(const FbView& picture) noexcept;

    [[nodiscard]] PictureSize output_size_() const noexcept {
        return PictureSize::of(output_.output_size());
    }

    hal::IFbScanout& scanout_;
    const IOutputGeometry& output_;
    hal::PhysRegion fb_;
    std::string mode_param_;
    FbShrink shrink_{};
    std::optional<CrtConsole> crt_console_{};
    FbView picture_{};
    FbTenancy tenancy_{};
    infra::Tally refused_{};
};

}
