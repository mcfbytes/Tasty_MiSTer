// SPDX-License-Identifier: GPL-3.0-or-later
#include "vt_ops.h"

#include <fcntl.h>
#include <linux/kd.h>
#include <linux/vt.h>
#include <sys/ioctl.h>
#include <termios.h>
#include <unistd.h>

#include <cerrno>
#include <optional>
#include <span>
#include <string_view>

#include "infra/error.h"
#include "infra/prelude.h"
#include "infra/unique_fd.h"
#include "os/path_buf.h"
#include "os/types.h"
#include "os/write_all.h"

namespace mister::os {

bool VtNumber::activate_on(int console_fd) const noexcept {
    return ::ioctl(console_fd, VT_ACTIVATE, static_cast<int>(v)) == 0;
}

namespace vt_ops {

namespace {

constexpr const char* kConsole = "/dev/tty0";

UniqueFd open_rw(const char* path) noexcept {
    return UniqueFd{::open(path, O_RDWR | O_NOCTTY | O_CLOEXEC | O_NONBLOCK)};
}

UniqueFd open_vt(VtNumber vt) noexcept {
    char path[kVtTtyPathBuf];
    if (!vt.tty_path(std::span<char>(path)))
        return {};
    return open_rw(path);
}

}

std::optional<VtNumber> active() noexcept {
    const UniqueFd fd = open_rw(kConsole);
    if (!fd.valid())
        return std::nullopt;
    vt_stat st{};
    if (::ioctl(fd.get(), VT_GETSTATE, &st) != 0)
        return std::nullopt;
    return VtNumber{st.v_active};
}

[[nodiscard]] Ex<void> activate(VtNumber vt) noexcept {
    const UniqueFd fd = open_rw(kConsole);
    if (!fd.valid())
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    if (!vt.activate_on(fd.get()))
        return std::unexpected(infra::errno_error(Errc::os, ERR_SITE(), errno));
    return {};
}

void blank(VtNumber vt) noexcept {
    const UniqueFd fd = open_vt(vt);
    if (!fd.valid())
        return;
    constexpr std::string_view kBlank = "\033[0m\033[?25l\033[37m\033[40m\033[2J\033[H";
    write_all_best_effort(fd, kBlank);
}

void restore_text(VtNumber vt) noexcept {
    const UniqueFd fd = open_vt(vt);
    if (!fd.valid())
        return;
    (void)::ioctl(fd.get(), KDSETMODE, KD_TEXT);
    (void)::ioctl(fd.get(), KDSKBMODE, K_XLATE);
    vt_mode mode{};
    mode.mode = VT_AUTO;
    (void)::ioctl(fd.get(), VT_SETMODE, &mode);
    termios t{};
    if (::tcgetattr(fd.get(), &t) == 0) {
        t.c_lflag |= ICANON | ECHO | ISIG | IEXTEN;
        t.c_oflag |= OPOST | ONLCR;
        (void)::tcsetattr(fd.get(), TCSANOW, &t);
    }
    constexpr std::string_view kShow = "\033[0m\033[2J\033[H\033[?25h";
    write_all_best_effort(fd, kShow);
}

std::optional<bool> text_mode(VtNumber vt) noexcept {
    const UniqueFd fd = open_vt(vt);
    if (!fd.valid())
        return std::nullopt;
    int mode = 0;
    if (::ioctl(fd.get(), KDGETMODE, &mode) != 0)
        return std::nullopt;
    return mode == KD_TEXT;
}

void graphics(VtNumber vt) noexcept {
    const UniqueFd fd = open_vt(vt);
    if (!fd.valid())
        return;
    constexpr std::string_view kHide = "\033[0m\033[?25l";
    write_all_best_effort(fd, kHide);
    (void)::ioctl(fd.get(), KDSETMODE, KD_GRAPHICS);
}

void text(VtNumber vt) noexcept {
    const UniqueFd fd = open_vt(vt);
    if (!fd.valid())
        return;
    (void)::ioctl(fd.get(), KDSETMODE, KD_TEXT);
}

void cursor(VtNumber vt, bool shown) noexcept {
    const UniqueFd fd = open_vt(vt);
    if (!fd.valid())
        return;
    write_all_best_effort(
        fd,
        shown ? std::string_view{"\033[?25h"} : std::string_view{"\033[?25l"}
    );
}

}

}
