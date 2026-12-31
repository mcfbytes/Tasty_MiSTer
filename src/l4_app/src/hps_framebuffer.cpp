// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/hps_framebuffer.h"

#include <fcntl.h>

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>

#include "hal/fb_layout.h"
#include "infra/stock_scan.h"
#include "infra/prelude.h"
#include "os/file_create.h"
#include "os/screen_types.h"
#include "os/types.h"
#include "os/write_all.h"

namespace mister::app {

FbScanWindow FbScanWindow::centred(const FbView& picture, PictureSize out) noexcept {
    return FbScanWindow{picture.size.centre_in(out)};
}

hal::FbScanBox FbScanWindow::scan_box() const noexcept {
    return hal::FbScanBox::at(box.left(), box.top(), box.columns(), box.lines());
}

Ex<void> HpsFramebuffer::publish_(const FbView& picture, const hal::FbScanBox& window) noexcept {
    return scanout_.show(
        hal::FbPicture{
            .first_pixel = fb_.phys.advanced(picture.offset),
            .width = picture.size.pixels().screen_columns(),
            .height = picture.size.lines().screen_lines(),
            .stride = picture.stride.line_bytes(),
            .layout = picture.layout,
            .window = window
        }
    );
}

void HpsFramebuffer::write_mode_param_(const FbView& picture) noexcept {
    const std::string line = picture.mode_line();
    constexpr os::OpenFlags kOpenFlags = os::OpenFlags::write_only().truncating();
    static_assert(kOpenFlags.open_word() == (O_WRONLY | O_CLOEXEC | O_TRUNC));
    const auto fd = os::open_existing(mode_param_.c_str(), kOpenFlags);
    if (!fd)
        return;
    if (!os::write_some(*fd, std::as_bytes(std::span(line))))
        refused_.add();
}

Ex<FbLease> HpsFramebuffer::raise(FbTenant who) noexcept {
    TASTY_SEAT_BODY(HpsFramebuffer);
    constexpr std::size_t kBytes8888 = 4;
    const PictureSize out = output_size_();
    if (fb_.len == 0 || out.width.empty() || out.rows.empty())
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 0});
    const bool crt = crt_console_ && who == FbTenant::Terminal;
    const PictureSize picture_size = crt ? crt_console_->size() : shrink_.of(out);

    const std::optional<os::LineBytes> grid = scanout_.caps().stride_grid;
    const RowBytes packed = picture_size.stride_bytes(PixelBytes::of(kBytes8888));
    const RowBytes stride = grid ? packed.on_grid(*grid) : packed;
    const FbView picture = FbView::of(
        picture_size,
        stride,
        hal::FbLayout::of(hal::FbFormat::Argb8888, hal::ChannelOrder::Bgr)
    );
    const FbTenancy before = tenancy_;
    const auto lease = tenancy_.claim(who);
    if (!lease)
        return std::unexpected(lease.error());
    picture_ = picture;
    write_mode_param_(picture_);
    if (tenancy_.held())
        return *lease;
    const auto published = publish_(picture_, FbScanWindow::whole(out).scan_box());
    if (!published) {
        tenancy_ = before;
        return std::unexpected(published.error());
    }
    return *lease;
}

Ex<FbLease> HpsFramebuffer::raise_view(FbTenant who, const FbView& view, FbReveal when) noexcept {
    TASTY_SEAT_BODY(HpsFramebuffer);
    const PictureSize out = output_size_();
    if (fb_.len == 0 || out.width.empty() || out.rows.empty())
        return std::unexpected(Error{Errc::negotiation, ERR_SITE(), 0});
    const std::uint64_t bytes = rows_span(view.stride, view.size.lines());
    if (view.offset > fb_.len || bytes > fb_.len - view.offset)
        return std::unexpected(Error{Errc::slot_range, ERR_SITE(), view.offset});
    FbView picture = view;

    if (picture.layout.format != hal::FbFormat::Rgb565)
        picture.layout = hal::FbLayout{picture.layout.format, hal::ChannelOrder::Bgr};
    const FbTenancy before = tenancy_;
    const auto lease = tenancy_.claim(who, FbShow::View);
    if (!lease)
        return std::unexpected(lease.error());
    picture_ = picture;
    if (tenancy_.held())
        return *lease;
    const hal::FbScanBox window = when == FbReveal::Held
        ? hal::FbScanBox::past_columns(out.pixels().screen_columns(), out.lines().screen_lines())
        : FbScanWindow::whole(out).scan_box();
    const auto published = publish_(picture_, window);
    if (!published) {
        tenancy_ = before;
        return std::unexpected(published.error());
    }
    return *lease;
}

Ex<void> HpsFramebuffer::reveal(const FbLease& lease) noexcept {
    TASTY_SEAT_BODY(HpsFramebuffer);
    if (!tenancy_.holds(lease))
        return std::unexpected(Error{Errc::busy, ERR_SITE(), 0});
    if (tenancy_.held())
        return {};
    return publish_(picture_, FbScanWindow::whole(output_size_()).scan_box());
}

Ex<void> HpsFramebuffer::drop(const FbLease& lease) noexcept {
    TASTY_SEAT_BODY(HpsFramebuffer);
    if (!tenancy_.holds(lease))
        return std::unexpected(Error{Errc::busy, ERR_SITE(), 0});
    if (tenancy_.held()) {
        tenancy_.release(lease);
        return {};
    }
    const auto published = scanout_.show_core();
    if (published)
        tenancy_.release(lease);
    return published;
}

void HpsFramebuffer::rewrite_mode(const FbLease& lease) noexcept {
    TASTY_SEAT_BODY(HpsFramebuffer);
    if (tenancy_.holds(lease))
        write_mode_param_(picture_);
}

bool HpsFramebuffer::take_fb_cmd(std::string_view line) noexcept {
    TASTY_SEAT_BODY(HpsFramebuffer);
    constexpr int kName8888 = 8888, kName1555 = 1555, kName565 = 565, kNamePal8 = 8;

    constexpr int kMinDivisor = 1, kMaxDivisor = 4, kMinSide = 120;

    constexpr std::size_t kDivisorFields = 3, kGeometryFields = 4;

    constexpr std::size_t kCmdDigitAt = 6;
    constexpr char kCmd2 = '2';
    constexpr std::size_t kBytes8888 = 4, kBytes16 = 2, kBytes8 = 1;
    constexpr std::size_t kStrideAlign = 16;
    if (!(tenancy_.claimed() && !tenancy_.held() && !tenancy_.viewing())) {
        refused_.add();
        return true;
    }
    const PictureSize out = output_size_();

    const auto after = [line](std::string_view name) -> std::optional<std::string_view> {
        if (!line.starts_with(name))
            return std::nullopt;
        return line.substr(name.size());
    };
    std::optional<std::string_view> divided = after("fb_cmd0");
    if (!divided)
        divided = after("fb_cmd2");
    const std::optional<std::string_view> sized = after("fb_cmd1");
    std::array<std::int32_t, kDivisorFields> by{};
    std::array<std::int32_t, kGeometryFields> geometry{};
    int fmt = 0;
    int rb = 0;
    int div = -1;
    int w = -1;
    int h = -1;
    PictureSize size{};
    bool accept = false;
    bool centred = false;
    bool write_param = true;
    if (divided && infra::stock_scan::scan_i32s(*divided, ' ', by) == by.size()) {
        fmt = by[0];
        rb = by[1];
        div = by[2];
        if (div >= kMinDivisor && div <= kMaxDivisor) {
            size = PictureSize{out.pixels().divided_by(div), out.lines().divided_by(div)};
            accept = true;
            write_param = line.size() > kCmdDigitAt && line[kCmdDigitAt] != kCmd2;
        }
    } else if (sized && infra::stock_scan::scan_i32s(*sized, ' ', geometry) == geometry.size()) {
        fmt = geometry[0];
        rb = geometry[1];
        w = geometry[2];
        h = geometry[3];

        const auto clamp_side = [](int requested, auto axis) noexcept {
            const int side = axis.template count<int>();
            return requested < kMinSide || requested > side ? side : requested;
        };
        w = clamp_side(w, out.pixels());
        h = clamp_side(h, out.lines());
        const PictureSize wanted{PicturePixels::of(w), PictureRows::of(h)};
        size = out.clamped_multiple_of(wanted, PicturePixels::of(kMinSide));
        accept = true;
        centred = true;
    }
    std::optional<hal::FbFormat> format;
    switch (fmt) {
        case kName8888:
            format = hal::FbFormat::Argb8888;
            break;
        case kName1555:
            format = hal::FbFormat::Argb1555;
            break;
        case kName565:
            format = hal::FbFormat::Rgb565;
            break;
        case kNamePal8:
            format = hal::FbFormat::Pal8;
            break;
        default:
            break;
    }
    if (!accept || !format) {
        refused_.add();
        return true;
    }
    std::size_t bpp = 0;
    switch (*format) {
        case hal::FbFormat::Argb8888:
            bpp = kBytes8888;
            break;
        case hal::FbFormat::Argb1555:
            bpp = kBytes16;
            break;
        case hal::FbFormat::Rgb565:
            bpp = kBytes16;
            break;
        case hal::FbFormat::Pal8:
            bpp = kBytes8;
            break;
    }
    const RowBytes stride = size.stride_bytes(PixelBytes::of(bpp), RowAlign::of(kStrideAlign));
    const FbView picture = FbView::of(
        size,
        stride,
        hal::FbLayout::of(*format, rb != 0 ? hal::ChannelOrder::Bgr : hal::ChannelOrder::Rgb)
    );
    picture_ = picture;
    const FbScanWindow window = centred ? FbScanWindow::centred(picture, out)
                                        : FbScanWindow::whole(out);
    if (!publish_(picture, window.scan_box()))
        refused_.add();
    if (write_param)
        write_mode_param_(picture);
    return true;
}

}
