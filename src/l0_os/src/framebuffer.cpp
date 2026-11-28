// SPDX-License-Identifier: GPL-3.0-or-later
#include "os/framebuffer.h"

#include <linux/fb.h>
#include <linux/ioctl.h>
#include <sys/ioctl.h>

#include <cerrno>

namespace mister::os {

namespace {

std::optional<fb_fix_screeninfo> fix_info(const UniqueFd& fd) noexcept {
    fb_fix_screeninfo fix{};
    if (::ioctl(fd.get(), FBIOGET_FSCREENINFO, &fix) < 0)
        return std::nullopt;
    return fix;
}

}

Framebuffer::Wait Framebuffer::wait_vsync() const noexcept {
    std::uint32_t zero = 0;
    if (::ioctl(fd_.get(), FBIO_WAITFORVSYNC, &zero) >= 0)
        return Wait::Edge;
    return errno == EINTR ? Wait::Interrupted : Wait::Failed;
}

std::optional<Framebuffer::Window> Framebuffer::window() const noexcept {
    const auto fix = fix_info(fd_);
    if (!fix)
        return std::nullopt;
    return Window{.start = PhysAddr{fix->smem_start}, .len = MapLength{fix->smem_len}};
}

std::optional<Framebuffer::Mode> Framebuffer::mode() const noexcept {
    fb_var_screeninfo var{};
    if (::ioctl(fd_.get(), FBIOGET_VSCREENINFO, &var) < 0)
        return std::nullopt;
    const auto fix = fix_info(fd_);
    if (!fix)
        return std::nullopt;
    return Mode{
        .width = ScreenColumns{var.xres},
        .height = ScreenLines{var.yres},
        .line = LineBytes{fix->line_length}
    };
}

bool Framebuffer::flush() const noexcept {

    constexpr unsigned kRequestFlush = 0xA0;
    return ::ioctl(fd_.get(), _IO('F', kRequestFlush)) == 0;
}

}
